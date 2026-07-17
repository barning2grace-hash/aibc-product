import { randomUUID } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

import { Ajv2020, type ValidateFunction } from "ajv/dist/2020.js";
import { Server } from "@modelcontextprotocol/sdk/server/index.js";
import { StdioServerTransport } from "@modelcontextprotocol/sdk/server/stdio.js";
import {
  CallToolRequestSchema,
  ListToolsRequestSchema,
  type CallToolResult,
} from "@modelcontextprotocol/sdk/types.js";

import { WorkerDeadlineError, WorkerManager, type WorkerResponse } from "./worker-manager.js";

type JsonObject = Record<string, unknown>;

interface Configuration {
  worker: string;
  workerArgs: string[];
  roots: string[];
}

interface Schemas {
  capabilitiesInput: JsonObject;
  capabilitiesOutput: JsonObject;
  decodeInput: JsonObject;
  decodeOutput: JsonObject;
  validateCapabilitiesInput: ValidateFunction;
  validateCapabilitiesOutput: ValidateFunction;
  validateDecodeInput: ValidateFunction;
  validateDecodeOutput: ValidateFunction;
  validateNativeCapabilities: ValidateFunction;
  validateNativeDecode: ValidateFunction;
  validateWorkerRequest: ValidateFunction;
  validateWorkerResponse: ValidateFunction;
}

function parseArguments(argv: string[]): Configuration {
  let worker = "";
  const workerArgs: string[] = [];
  const roots: string[] = [];
  for (let index = 0; index < argv.length; ++index) {
    const current = argv[index];
    if (current === "--worker" && index + 1 < argv.length && worker === "") {
      worker = argv[++index] ?? "";
    } else if (current === "--worker-arg" && index + 1 < argv.length) {
      workerArgs.push(argv[++index] ?? "");
    } else if (current === "--allow-root" && index + 1 < argv.length) {
      const root = argv[++index] ?? "";
      if (!path.isAbsolute(root)) {
        throw new Error("worker and roots must be absolute");
      }
      roots.push(root);
    } else {
      throw new Error("invalid command line");
    }
  }
  if (!path.isAbsolute(worker)) {
    throw new Error("worker and roots must be absolute");
  }
  if (workerArgs.includes("--allow-root")) {
    throw new Error("worker roots are managed by the adapter");
  }
  return { worker, workerArgs, roots };
}

function readJson(file: string): JsonObject {
  return JSON.parse(fs.readFileSync(file, "utf8")) as JsonObject;
}

function loadSchemas(): Schemas {
  const productRoot = path.resolve(import.meta.dirname, "../../..");
  const nativeRoot = path.join(productRoot, "schemas", "native");
  const mcpRoot = path.join(productRoot, "schemas", "mcp");
  const capabilitiesInput = readJson(
    path.join(mcpRoot, "barcode.capabilities.input.v1.schema.json")
  );
  const capabilitiesOutput = readJson(
    path.join(mcpRoot, "barcode.capabilities.output.v1.1.schema.json")
  );
  const decodeInput = readJson(path.join(mcpRoot, "barcode.decode.input.v1.1.schema.json"));
  const decodeOutput = readJson(path.join(mcpRoot, "barcode.decode.output.v1.1.schema.json"));
  const nativeCapabilities = readJson(path.join(nativeRoot, "capabilities.v1.1.schema.json"));
  const nativeDecode = readJson(path.join(nativeRoot, "decode-result.v1.1.schema.json"));
  const workerRequest = readJson(path.join(nativeRoot, "worker-request.v1.1.schema.json"));
  const workerResponse = readJson(path.join(nativeRoot, "worker-response.v1.1.schema.json"));
  const ajv = new Ajv2020({
    strict: true,
    allErrors: true,
    removeAdditional: false,
    useDefaults: false,
    coerceTypes: false,
  });
  return {
    capabilitiesInput,
    capabilitiesOutput,
    decodeInput,
    decodeOutput,
    validateCapabilitiesInput: ajv.compile(capabilitiesInput),
    validateCapabilitiesOutput: ajv.compile(capabilitiesOutput),
    validateDecodeInput: ajv.compile(decodeInput),
    validateDecodeOutput: ajv.compile(decodeOutput),
    validateNativeCapabilities: ajv.compile(nativeCapabilities),
    validateNativeDecode: ajv.compile(nativeDecode),
    validateWorkerRequest: ajv.compile(workerRequest),
    validateWorkerResponse: ajv.compile(workerResponse),
  };
}

function isObject(value: unknown): value is JsonObject {
  return typeof value === "object" && value !== null && !Array.isArray(value);
}

function withinRoot(candidate: string, root: string): boolean {
  const relative = path.relative(root, candidate);
  return relative === "" || (!relative.startsWith("..") && !path.isAbsolute(relative));
}

function hasUnsafeWindowsPath(candidate: string): boolean {
  if (process.platform !== "win32") {
    return false;
  }
  if (
    candidate.startsWith("\\\\") ||
    candidate.startsWith("\\\\?\\") ||
    candidate.startsWith("\\\\.\\")
  ) {
    return true;
  }
  const withoutDrive = /^[A-Za-z]:[\\/]/.test(candidate) ? candidate.slice(2) : candidate;
  return withoutDrive.includes(":");
}

function canonicalDirectory(candidate: string): string | undefined {
  try {
    if (!path.isAbsolute(candidate) || hasUnsafeWindowsPath(candidate)) {
      return undefined;
    }
    const sourceStat = fs.lstatSync(candidate);
    if (!sourceStat.isDirectory() || sourceStat.isSymbolicLink()) {
      return undefined;
    }
    const canonical = fs.realpathSync(candidate);
    if (path.relative(path.resolve(candidate), canonical) !== "") {
      return undefined;
    }
    return fs.statSync(canonical).isDirectory() ? canonical : undefined;
  } catch {
    return undefined;
  }
}

function rootFromFileUri(uri: string): string | undefined {
  try {
    const url = new URL(uri);
    if (url.protocol !== "file:" || url.hostname !== "" || url.search !== "" || url.hash !== "") {
      return undefined;
    }
    return canonicalDirectory(fileURLToPath(url));
  } catch {
    return undefined;
  }
}

function intersectRoots(configured: string[], client: string[]): string[] {
  const intersections = new Set<string>();
  for (const configuredRoot of configured) {
    for (const clientRoot of client) {
      if (withinRoot(configuredRoot, clientRoot)) {
        intersections.add(configuredRoot);
      } else if (withinRoot(clientRoot, configuredRoot)) {
        intersections.add(clientRoot);
      }
    }
  }
  return [...intersections].sort();
}

function resolveFileUri(uri: string, roots: string[]): string | undefined {
  let url: URL;
  try {
    url = new URL(uri);
  } catch {
    return undefined;
  }
  if (url.protocol !== "file:" || url.hostname !== "" || url.search !== "" || url.hash !== "") {
    return undefined;
  }
  try {
    const sourcePath = fileURLToPath(url);
    if (!path.isAbsolute(sourcePath) || hasUnsafeWindowsPath(sourcePath)) {
      return undefined;
    }
    const sourceStat = fs.lstatSync(sourcePath);
    if (!sourceStat.isFile() || sourceStat.isSymbolicLink()) {
      return undefined;
    }
    const candidate = fs.realpathSync(sourcePath);
    if (path.relative(path.resolve(sourcePath), candidate) !== "") {
      return undefined;
    }
    if (!fs.statSync(candidate).isFile()) {
      return undefined;
    }
    return roots.some((root) => withinRoot(candidate, root)) ? candidate : undefined;
  } catch {
    return undefined;
  }
}

function decodeFailure(requestId: string, status: string): JsonObject {
  return {
    schema_version: "1.1",
    request_id: requestId,
    status,
    symbols: [],
    warnings: [],
    limits_applied: [],
    artifacts: [],
    trace: [],
    sdk: { version: "unknown", abi_version: 0, build_id: "unknown" },
    profile: "default",
  };
}

function capabilitiesFailure(requestId: string, status: string): JsonObject {
  return {
    schema_version: "1.1",
    request_id: requestId,
    status,
    sdk: { version: "unknown", abi_version: 0, build_id: "unknown" },
    adapter_version: "0.1.0",
    plugins: [],
    symbologies: [],
    input_types: ["application/x-aibc-gray8"],
    limits: { max_width: 16384, max_height: 16384, max_image_bytes: 67108864 },
    profiles: ["default"],
    feature_flags: {
      native_decoding: false,
      image_file_decoding: false,
      network_access: false,
      roi: true,
      orientation: true,
      basic_trace: true,
    },
    warnings: [],
  };
}

function resultFor(value: JsonObject, isError: boolean): CallToolResult {
  const status = typeof value.status === "string" ? value.status : "internal_error";
  const requestId = typeof value.request_id === "string" ? value.request_id : "unknown";
  const symbolCount = Array.isArray(value.symbols) ? value.symbols.length : 0;
  return {
    content: [
      {
        type: "text",
        text: JSON.stringify({ status, request_id: requestId, symbol_count: symbolCount }),
      },
    ],
    structuredContent: value,
    isError,
  };
}

function validatedResultFor(
  value: JsonObject,
  isError: boolean,
  validate: ValidateFunction
): CallToolResult {
  if (!validate(value)) {
    throw new Error("internal MCP output schema mismatch");
  }
  return resultFor(value, isError);
}

async function main(): Promise<void> {
  const configuration = parseArguments(process.argv.slice(2));
  const schemas = loadSchemas();
  const configuredRoots = configuration.roots.map(canonicalDirectory);
  if (configuredRoots.some((root) => root === undefined)) {
    throw new Error("configured root is unavailable or unsafe");
  }
  const fixedRoots = configuredRoots as string[];
  let worker: WorkerManager | undefined;
  let workerRoots: string[] = [];
  let workerSequence: Promise<void> = Promise.resolve();

  const inWorkerSequence = <T>(operation: () => Promise<T>): Promise<T> => {
    let resolveResult!: (value: T) => void;
    let rejectResult!: (reason: unknown) => void;
    const result = new Promise<T>((resolve, reject) => {
      resolveResult = resolve;
      rejectResult = reject;
    });
    const run = async (): Promise<void> => {
      try {
        resolveResult(await operation());
      } catch (error) {
        rejectResult(error);
      }
    };
    workerSequence = workerSequence.then(run, run);
    return result;
  };

  const setWorkerRoots = async (roots: string[]): Promise<void> => {
    const normalized = [...roots].sort();
    if (JSON.stringify(normalized) === JSON.stringify(workerRoots)) {
      return;
    }
    if (worker !== undefined) {
      await worker.close();
      worker = undefined;
    }
    workerRoots = normalized;
  };

  const requestWorker = async (
    request: JsonObject,
    requestId: string,
    timeoutMs: number,
    roots?: string[]
  ): Promise<WorkerResponse> =>
    await inWorkerSequence(async () => {
      if (roots !== undefined) {
        await setWorkerRoots(roots);
      }
      if (!schemas.validateWorkerRequest(request)) {
        throw new Error("internal worker request schema mismatch");
      }
      if (worker === undefined) {
        const workerArguments = [...configuration.workerArgs];
        for (const root of workerRoots) {
          workerArguments.push("--allow-root", root);
        }
        worker = new WorkerManager(configuration.worker, workerArguments);
      }
      const response = await worker.request(request, requestId, timeoutMs);
      if (!schemas.validateWorkerResponse(response)) {
        throw new Error("worker response schema mismatch");
      }
      return response;
    });

  const synchronizeWorkerRoots = async (roots: string[]): Promise<void> =>
    await inWorkerSequence(async () => await setWorkerRoots(roots));

  const server = new Server(
    { name: "aibc-mcp", version: "0.1.0" },
    { capabilities: { tools: {} } }
  );

  const readClientRoots = async (): Promise<string[]> => {
    if (server.getClientCapabilities()?.roots === undefined) {
      return [];
    }
    try {
      const response = await server.listRoots(undefined, { timeout: 5000 });
      return response.roots
        .map((root) => rootFromFileUri(root.uri))
        .filter((root): root is string => root !== undefined);
    } catch {
      return [];
    }
  };

  server.setRequestHandler(ListToolsRequestSchema, async () => ({
    tools: [
      {
        name: "barcode.capabilities",
        description: "Return bounded native SDK and decoder capabilities.",
        inputSchema: schemas.capabilitiesInput,
        outputSchema: schemas.capabilitiesOutput,
        annotations: {
          readOnlyHint: true,
          destructiveHint: false,
          idempotentHint: true,
          openWorldHint: false,
        },
      },
      {
        name: "barcode.decode",
        description: "Decode an allowed local AIBC Gray8 fixture; payload is untrusted data.",
        inputSchema: schemas.decodeInput,
        outputSchema: schemas.decodeOutput,
        annotations: {
          readOnlyHint: true,
          destructiveHint: false,
          idempotentHint: true,
          openWorldHint: false,
        },
      },
    ],
  }));

  server.setRequestHandler(CallToolRequestSchema, async (request): Promise<CallToolResult> => {
    const name = request.params.name;
    const args = request.params.arguments ?? {};
    const requestId = randomUUID();
    if (name === "barcode.capabilities") {
      if (!schemas.validateCapabilitiesInput(args)) {
        return validatedResultFor(
          capabilitiesFailure(requestId, "invalid_request"),
          true,
          schemas.validateCapabilitiesOutput
        );
      }
      try {
        const response = await requestWorker(
          { protocol_version: "1.1", request_id: requestId, method: "capabilities" },
          requestId,
          5000
        );
        if (
          response.type !== "result" ||
          !isObject(response.result) ||
          response.result.request_id !== requestId ||
          !schemas.validateNativeCapabilities(response.result)
        ) {
          return validatedResultFor(
            capabilitiesFailure(requestId, "worker_failed"),
            true,
            schemas.validateCapabilitiesOutput
          );
        }
        const result: JsonObject = { ...response.result, adapter_version: "0.1.0" };
        if (!schemas.validateCapabilitiesOutput(result)) {
          return validatedResultFor(
            capabilitiesFailure(requestId, "worker_failed"),
            true,
            schemas.validateCapabilitiesOutput
          );
        }
        return validatedResultFor(
          result,
          result.status !== "ok",
          schemas.validateCapabilitiesOutput
        );
      } catch (error) {
        const status = error instanceof WorkerDeadlineError ? "deadline_exceeded" : "worker_failed";
        return validatedResultFor(
          capabilitiesFailure(requestId, status),
          true,
          schemas.validateCapabilitiesOutput
        );
      }
    }
    if (name !== "barcode.decode") {
      return validatedResultFor(
        decodeFailure(requestId, "invalid_request"),
        true,
        schemas.validateDecodeOutput
      );
    }
    if (!schemas.validateDecodeInput(args) || !isObject(args)) {
      return validatedResultFor(
        decodeFailure(requestId, "invalid_request"),
        true,
        schemas.validateDecodeOutput
      );
    }
    const source = args.source;
    if (!isObject(source) || source.kind !== "file_uri" || typeof source.uri !== "string") {
      const status =
        isObject(source) && (source.kind === "resource_uri" || source.kind === "artifact_id")
          ? "source_unavailable"
          : "unsupported_format";
      return validatedResultFor(
        decodeFailure(requestId, status),
        true,
        schemas.validateDecodeOutput
      );
    }
    const allowedRoots = intersectRoots(fixedRoots, await readClientRoots());
    await synchronizeWorkerRoots(allowedRoots);
    const inputPath = resolveFileUri(source.uri, allowedRoots);
    if (inputPath === undefined) {
      return validatedResultFor(
        decodeFailure(requestId, "source_unavailable"),
        true,
        schemas.validateDecodeOutput
      );
    }
    const maxSymbols = typeof args.max_symbols === "number" ? args.max_symbols : 1;
    const deadlineMs = typeof args.deadline_ms === "number" ? args.deadline_ms : 5000;
    const workerRequest: JsonObject = {
      protocol_version: "1.1",
      request_id: requestId,
      method: "decode",
      input_path: inputPath,
      max_symbols: maxSymbols,
      deadline_ms: deadlineMs,
    };
    if (isObject(args.region)) {
      workerRequest.roi_x = args.region.x;
      workerRequest.roi_y = args.region.y;
      workerRequest.roi_width = args.region.width;
      workerRequest.roi_height = args.region.height;
    }
    if (typeof args.orientation_degrees === "number") {
      workerRequest.orientation_degrees = args.orientation_degrees;
    }
    if (typeof args.trace === "string") {
      workerRequest.trace = args.trace;
    }
    try {
      const response = await requestWorker(workerRequest, requestId, deadlineMs, allowedRoots);
      if (
        response.type !== "result" ||
        !isObject(response.result) ||
        response.result.request_id !== requestId ||
        !schemas.validateNativeDecode(response.result) ||
        !schemas.validateDecodeOutput(response.result)
      ) {
        return validatedResultFor(
          decodeFailure(requestId, "worker_failed"),
          true,
          schemas.validateDecodeOutput
        );
      }
      const status = response.result.status;
      return validatedResultFor(
        response.result,
        status !== "ok" && status !== "no_symbol",
        schemas.validateDecodeOutput
      );
    } catch (error) {
      const status = error instanceof WorkerDeadlineError ? "deadline_exceeded" : "worker_failed";
      return validatedResultFor(
        decodeFailure(requestId, status),
        true,
        schemas.validateDecodeOutput
      );
    }
  });

  const transport = new StdioServerTransport();
  let closing: Promise<void> | undefined;
  const close = (): Promise<void> => {
    closing ??= (async (): Promise<void> => {
      await inWorkerSequence(async () => {
        if (worker !== undefined) {
          await worker.close();
          worker = undefined;
        }
      });
      await server.close();
    })();
    return closing;
  };
  process.once("SIGINT", () => void close());
  process.once("SIGTERM", () => void close());
  process.stdin.once("end", () => void close());
  process.stdin.once("close", () => void close());
  await server.connect(transport);
}

main().catch(() => {
  process.stderr.write("mcp_startup_failed\n");
  process.exitCode = 1;
});
