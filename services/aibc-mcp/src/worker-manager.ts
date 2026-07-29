import { spawn, type ChildProcessWithoutNullStreams } from "node:child_process";
import path from "node:path";
import { TextDecoder } from "node:util";

export const MAX_WORKER_REQUEST_BYTES = 64 * 1024;
export const MAX_WORKER_RESPONSE_BYTES = 16 * 1024 * 1024;

export type WorkerProtocolVersion = "1.0" | "1.1";

export interface WorkerResponse {
  protocol_version: WorkerProtocolVersion;
  request_id: string | null;
  type: "result" | "error";
  result?: Record<string, unknown>;
  error?: { code: string; message: string; retryable: boolean };
}

interface Pending {
  id: string;
  protocolVersion: WorkerProtocolVersion;
  resolve: (value: WorkerResponse) => void;
  reject: (reason: Error) => void;
  timer: NodeJS.Timeout;
}

function hasDuplicateObjectKey(source: string): boolean {
  let index = 0;
  let duplicate = false;

  const skipWhitespace = (): void => {
    while (/\s/u.test(source[index] ?? "")) {
      ++index;
    }
  };

  const readString = (): string => {
    const start = index;
    if (source[index++] !== '"') {
      throw new Error("expected JSON string");
    }
    while (index < source.length) {
      const current = source[index++];
      if (current === '"') {
        return JSON.parse(source.slice(start, index)) as string;
      }
      if (current === "\\") {
        const escape = source[index++];
        if (escape === "u") {
          index += 4;
        }
      }
    }
    throw new Error("unterminated JSON string");
  };

  const visitValue = (): void => {
    skipWhitespace();
    const current = source[index];
    if (current === "{") {
      ++index;
      skipWhitespace();
      const keys = new Set<string>();
      if (source[index] === "}") {
        ++index;
        return;
      }
      for (;;) {
        skipWhitespace();
        const key = readString();
        if (keys.has(key)) {
          duplicate = true;
        }
        keys.add(key);
        skipWhitespace();
        if (source[index++] !== ":") {
          throw new Error("expected JSON object separator");
        }
        visitValue();
        skipWhitespace();
        const separator = source[index++];
        if (separator === "}") {
          return;
        }
        if (separator !== ",") {
          throw new Error("expected JSON object delimiter");
        }
      }
    }
    if (current === "[") {
      ++index;
      skipWhitespace();
      if (source[index] === "]") {
        ++index;
        return;
      }
      for (;;) {
        visitValue();
        skipWhitespace();
        const separator = source[index++];
        if (separator === "]") {
          return;
        }
        if (separator !== ",") {
          throw new Error("expected JSON array delimiter");
        }
      }
    }
    if (current === '"') {
      readString();
      return;
    }
    const start = index;
    while (index < source.length && !/[\s,\]}]/u.test(source[index] ?? "")) {
      ++index;
    }
    if (index === start) {
      throw new Error("expected JSON value");
    }
  };

  visitValue();
  skipWhitespace();
  if (index !== source.length) {
    throw new Error("unexpected JSON suffix");
  }
  return duplicate;
}

export class WorkerDeadlineError extends Error {
  public constructor() {
    super("worker deadline exceeded");
    this.name = "WorkerDeadlineError";
  }
}

export class WorkerManager {
  readonly #command: string;
  readonly #args: string[];
  #child: ChildProcessWithoutNullStreams | undefined;
  #buffer = Buffer.alloc(0);
  #pending: Pending | undefined;
  #queue: Promise<void> = Promise.resolve();
  #closed = false;
  #lastProtocolVersion: WorkerProtocolVersion | undefined;

  public constructor(command: string, args: string[]) {
    if (!path.isAbsolute(command)) {
      throw new Error("worker command must be absolute");
    }
    this.#command = command;
    this.#args = [...args];
  }

  public request(
    request: Record<string, unknown>,
    requestId: string,
    timeoutMs: number
  ): Promise<WorkerResponse> {
    if (this.#closed) {
      return Promise.reject(new Error("worker manager is closed"));
    }
    if (!Number.isSafeInteger(timeoutMs) || timeoutMs <= 0) {
      return Promise.reject(new WorkerDeadlineError());
    }
    const protocolVersion = request.protocol_version;
    if (protocolVersion !== "1.0" && protocolVersion !== "1.1") {
      return Promise.reject(new Error("unsupported worker protocol"));
    }
    const deadline = Date.now() + timeoutMs;
    let resolveResult!: (value: WorkerResponse) => void;
    let rejectResult!: (reason: Error) => void;
    const result = new Promise<WorkerResponse>((resolve, reject) => {
      resolveResult = resolve;
      rejectResult = reject;
    });
    const operation = async (): Promise<void> => {
      try {
        const remaining = deadline - Date.now();
        if (remaining <= 0) {
          throw new WorkerDeadlineError();
        }
        resolveResult(await this.#send(request, requestId, remaining, protocolVersion));
      } catch (error) {
        rejectResult(error instanceof Error ? error : new Error("worker failure"));
      }
    };
    this.#queue = this.#queue.then(operation, operation);
    return result;
  }

  async #send(
    request: Record<string, unknown>,
    requestId: string,
    remainingMs: number,
    protocolVersion: WorkerProtocolVersion
  ): Promise<WorkerResponse> {
    const encoded = JSON.stringify(request);
    if (Buffer.byteLength(encoded, "utf8") > MAX_WORKER_REQUEST_BYTES) {
      throw new Error("worker request exceeds line limit");
    }
    const child = this.#ensureChild();
    this.#lastProtocolVersion = protocolVersion;
    return await new Promise<WorkerResponse>((resolve, reject) => {
      const timer = setTimeout(
        () => {
          if (this.#pending?.id === requestId) {
            this.#pending = undefined;
          }
          reject(new WorkerDeadlineError());
          this.#terminate(child);
        },
        Math.max(1, remainingMs)
      );
      this.#pending = { id: requestId, protocolVersion, resolve, reject, timer };
      child.stdin.write(`${encoded}\n`, "utf8", (error) => {
        if (error && this.#child === child && this.#pending?.id === requestId) {
          clearTimeout(timer);
          this.#pending = undefined;
          reject(new Error("worker write failed"));
          this.#terminate(child);
        }
      });
    });
  }

  #ensureChild(): ChildProcessWithoutNullStreams {
    if (this.#child !== undefined && !this.#child.killed && this.#child.exitCode === null) {
      return this.#child;
    }
    const environment: NodeJS.ProcessEnv = {};
    environment.PATH = "";
    environment.LD_LIBRARY_PATH = "";
    if (process.platform === "win32") {
      for (const name of ["SystemRoot", "WINDIR"]) {
        if (process.env[name] !== undefined) {
          environment[name] = process.env[name];
        }
      }
    }
    const child = spawn(this.#command, this.#args, {
      shell: false,
      windowsHide: true,
      stdio: ["pipe", "pipe", "pipe"],
      env: environment,
      cwd: path.dirname(this.#command),
    });
    this.#child = child;
    this.#buffer = Buffer.alloc(0);
    child.stdout.on("data", (chunk: Buffer) => this.#onData(child, chunk));
    child.stderr.on("data", () => {
      // Worker/plugin diagnostics are untrusted and may contain paths or payloads.
    });
    child.on("exit", () => {
      if (this.#child !== child) {
        return;
      }
      this.#child = undefined;
      this.#buffer = Buffer.alloc(0);
      this.#rejectPending(new Error("worker exited"));
    });
    child.on("error", () => {
      if (this.#child === child) {
        this.#rejectPending(new Error("worker failed"));
        this.#terminate(child);
      }
    });
    return child;
  }

  #onData(child: ChildProcessWithoutNullStreams, chunk: Buffer): void {
    if (this.#child !== child) {
      return;
    }
    this.#buffer = Buffer.concat([this.#buffer, chunk]);
    const newline = this.#buffer.indexOf(0x0a);
    if (newline < 0) {
      if (this.#buffer.length > MAX_WORKER_RESPONSE_BYTES) {
        this.#rejectPending(new Error("worker response exceeds line limit"));
        this.#terminate(child);
      }
      return;
    }
    const lineBytes = this.#buffer.subarray(0, newline);
    const remainder = this.#buffer.subarray(newline + 1);
    this.#buffer = Buffer.alloc(0);
    const logicalLength = lineBytes.at(-1) === 0x0d ? lineBytes.length - 1 : lineBytes.length;
    if (logicalLength > MAX_WORKER_RESPONSE_BYTES) {
      this.#rejectPending(new Error("worker response exceeds line limit"));
      this.#terminate(child);
      return;
    }
    if (remainder.length !== 0) {
      this.#rejectPending(new Error("worker emitted unsolicited output"));
      this.#terminate(child);
      return;
    }
    const withoutCr = lineBytes.subarray(0, logicalLength);
    let line: string;
    try {
      line = new TextDecoder("utf-8", { fatal: true }).decode(withoutCr);
    } catch {
      this.#rejectPending(new Error("worker returned invalid UTF-8"));
      this.#terminate(child);
      return;
    }
    let parsed: unknown;
    try {
      if (hasDuplicateObjectKey(line)) {
        this.#rejectPending(new Error("worker returned duplicate JSON key"));
        this.#terminate(child);
        return;
      }
      parsed = JSON.parse(line) as unknown;
    } catch {
      this.#rejectPending(new Error("worker returned malformed JSON"));
      this.#terminate(child);
      return;
    }
    const pending = this.#pending;
    if (
      pending === undefined ||
      typeof parsed !== "object" ||
      parsed === null ||
      Array.isArray(parsed) ||
      !("protocol_version" in parsed) ||
      parsed.protocol_version !== pending.protocolVersion ||
      !("request_id" in parsed) ||
      parsed.request_id !== pending.id ||
      !("type" in parsed) ||
      (parsed.type !== "result" && parsed.type !== "error")
    ) {
      this.#rejectPending(new Error("worker response mismatch"));
      this.#terminate(child);
      return;
    }
    clearTimeout(pending.timer);
    this.#pending = undefined;
    pending.resolve(parsed as WorkerResponse);
  }

  #rejectPending(error: Error): void {
    const pending = this.#pending;
    if (pending !== undefined) {
      clearTimeout(pending.timer);
      this.#pending = undefined;
      pending.reject(error);
    }
  }

  #terminate(child: ChildProcessWithoutNullStreams | undefined = this.#child): void {
    if (child !== undefined && this.#child === child) {
      this.#child = undefined;
      this.#buffer = Buffer.alloc(0);
      child.kill();
    }
  }

  public async close(): Promise<void> {
    this.#closed = true;
    await this.#queue;
    const child = this.#child;
    if (child !== undefined) {
      const protocolVersion = this.#lastProtocolVersion ?? "1.1";
      try {
        await this.#send(
          { protocol_version: protocolVersion, request_id: "mcp-shutdown", method: "shutdown" },
          "mcp-shutdown",
          1000,
          protocolVersion
        );
      } catch {
        // A failed shutdown is followed by an idempotent process termination.
      }
    }
    this.#terminate(this.#child);
  }
}
