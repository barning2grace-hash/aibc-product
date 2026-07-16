import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { pathToFileURL } from "node:url";

import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";
import { ListRootsRequestSchema } from "@modelcontextprotocol/sdk/types.js";

async function callFakeWorker({ mode, name, arguments: args, root, rootProvider }) {
  const workerArgs = [
    path.resolve("dist/index.js"),
    "--worker",
    process.execPath,
    "--worker-arg",
    path.resolve("test/fake-worker.mjs"),
    "--worker-arg",
    mode,
  ];
  if (root !== undefined) {
    workerArgs.push("--allow-root", root);
  }
  const transport = new StdioClientTransport({
    command: process.execPath,
    args: workerArgs,
    stderr: "pipe",
  });
  const client = new Client(
    { name: "aibc-test", version: "0.1.0" },
    { capabilities: rootProvider === undefined ? {} : { roots: {} } }
  );
  if (rootProvider !== undefined) {
    client.setRequestHandler(ListRootsRequestSchema, async () => ({
      roots: rootProvider().map((value) => ({ uri: pathToFileURL(value).href })),
    }));
  }
  try {
    await client.connect(transport);
    return await client.callTool({ name, arguments: args });
  } finally {
    await client.close();
  }
}

test("stdio MCP exposes only the M0 tools and delegates decode to a worker", async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "aibc-mcp-"));
  const image = path.join(temporary, "fixture.aibcgray8");
  fs.writeFileSync(image, Buffer.from([0]));
  const server = path.resolve("dist/index.js");
  const fakeWorker = path.resolve("test/fake-worker.mjs");
  const transport = new StdioClientTransport({
    command: process.execPath,
    args: [
      server,
      "--worker",
      process.execPath,
      "--worker-arg",
      fakeWorker,
      "--allow-root",
      temporary,
    ],
    stderr: "pipe",
  });
  const client = new Client(
    { name: "aibc-test", version: "0.1.0" },
    { capabilities: { roots: {} } }
  );
  client.setRequestHandler(ListRootsRequestSchema, async () => ({
    roots: [{ uri: pathToFileURL(temporary).href }],
  }));
  try {
    await client.connect(transport);
    const tools = await client.listTools();
    assert.deepEqual(tools.tools.map((tool) => tool.name).sort(), [
      "barcode.capabilities",
      "barcode.decode",
    ]);
    for (const tool of tools.tools) {
      assert.deepEqual(tool.annotations, {
        readOnlyHint: true,
        destructiveHint: false,
        idempotentHint: true,
        openWorldHint: false,
      });
      assert.equal(tool.inputSchema.additionalProperties, false);
      assert.equal(tool.outputSchema.additionalProperties, false);
    }
    const capabilities = await client.callTool({ name: "barcode.capabilities", arguments: {} });
    assert.equal(capabilities.isError, false);
    assert.equal(capabilities.structuredContent?.status, "ok");
    const decoded = await client.callTool({
      name: "barcode.decode",
      arguments: { source: { kind: "file_uri", uri: pathToFileURL(image).href } },
    });
    assert.equal(decoded.isError, false, JSON.stringify(decoded));
    assert.equal(decoded.structuredContent?.status, "no_symbol");
    const unsupported = await client.callTool({
      name: "barcode.decode",
      arguments: {
        source: { kind: "base64", mime_type: "image/png", data: "AA==" },
      },
    });
    assert.equal(unsupported.isError, true);
    assert.equal(unsupported.structuredContent?.status, "unsupported_format");
  } finally {
    await client.close();
    fs.rmSync(temporary, { recursive: true, force: true });
  }
});

test("invalid MCP input is rejected without starting the worker", async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "aibc-mcp-invalid-"));
  const marker = path.join(temporary, "worker-started");
  const transport = new StdioClientTransport({
    command: process.execPath,
    args: [
      path.resolve("dist/index.js"),
      "--worker",
      process.execPath,
      "--worker-arg",
      path.resolve("test/fake-worker.mjs"),
      "--worker-arg",
      "marker",
      "--worker-arg",
      marker,
      "--allow-root",
      temporary,
    ],
    stderr: "pipe",
  });
  const client = new Client({ name: "aibc-test", version: "0.1.0" });
  try {
    await client.connect(transport);
    const result = await client.callTool({
      name: "barcode.decode",
      arguments: { source: { kind: "base64", mime_type: "image/png", data: "AA==" } },
    });
    assert.equal(result.isError, true);
    assert.equal(result.structuredContent?.status, "unsupported_format");
    const capabilities = await client.callTool({
      name: "barcode.capabilities",
      arguments: { unexpected: true },
    });
    assert.equal(capabilities.isError, true);
    assert.equal(capabilities.structuredContent?.status, "invalid_request");
    assert.ok(Array.isArray(capabilities.structuredContent?.plugins));
    const unsupportedProfile = await client.callTool({
      name: "barcode.decode",
      arguments: {
        source: { kind: "file_uri", uri: pathToFileURL(marker).href },
        profile: "fast",
      },
    });
    assert.equal(unsupportedProfile.isError, true);
    assert.equal(unsupportedProfile.structuredContent?.status, "invalid_request");
    assert.equal(fs.existsSync(marker), false);
  } finally {
    await client.close();
    fs.rmSync(temporary, { recursive: true, force: true });
  }
});

for (const [mode, expected] of [
  ["invalid-capability", "worker_failed"],
  ["crash", "worker_failed"],
  ["capability-unavailable", "plugin_unavailable"],
]) {
  test(`capabilities maps ${mode} to a schema-valid error`, async () => {
    const result = await callFakeWorker({
      mode,
      name: "barcode.capabilities",
      arguments: {},
    });
    assert.equal(result.isError, true);
    assert.equal(result.structuredContent?.status, expected);
    assert.ok(Array.isArray(result.structuredContent?.plugins));
    assert.equal(typeof result.structuredContent?.feature_flags, "object");
  });
}

for (const mode of ["body-wrong-id", "invalid-output", "invalid-artifact"]) {
  test(`decode rejects ${mode} result data`, async () => {
    const temporary = fs.mkdtempSync(path.join(os.tmpdir(), `aibc-mcp-${mode}-`));
    const image = path.join(temporary, "fixture.aibcgray8");
    fs.writeFileSync(image, Buffer.from([0]));
    try {
      const result = await callFakeWorker({
        mode,
        name: "barcode.decode",
        arguments: { source: { kind: "file_uri", uri: pathToFileURL(image).href } },
        root: temporary,
        rootProvider: () => [temporary],
      });
      assert.equal(result.isError, true);
      assert.equal(result.structuredContent?.status, "worker_failed");
    } finally {
      fs.rmSync(temporary, { recursive: true, force: true });
    }
  });
}

test("decode maps the external Worker deadline", async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "aibc-mcp-deadline-"));
  const image = path.join(temporary, "fixture.aibcgray8");
  fs.writeFileSync(image, Buffer.from([0]));
  try {
    const result = await callFakeWorker({
      mode: "timeout",
      name: "barcode.decode",
      arguments: {
        source: { kind: "file_uri", uri: pathToFileURL(image).href },
        deadline_ms: 50,
      },
      root: temporary,
      rootProvider: () => [temporary],
    });
    assert.equal(result.isError, true);
    assert.equal(result.structuredContent?.status, "deadline_exceeded");
  } finally {
    fs.rmSync(temporary, { recursive: true, force: true });
  }
});

test("decode revokes a client root during the session", async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "aibc-mcp-roots-"));
  const image = path.join(temporary, "fixture.aibcgray8");
  fs.writeFileSync(image, Buffer.from([0]));
  let allowed = true;
  const workerArgs = [
    path.resolve("dist/index.js"),
    "--worker",
    process.execPath,
    "--worker-arg",
    path.resolve("test/fake-worker.mjs"),
    "--allow-root",
    temporary,
  ];
  const transport = new StdioClientTransport({
    command: process.execPath,
    args: workerArgs,
    stderr: "pipe",
  });
  const client = new Client(
    { name: "aibc-test", version: "0.1.0" },
    { capabilities: { roots: {} } }
  );
  client.setRequestHandler(ListRootsRequestSchema, async () => ({
    roots: allowed ? [{ uri: pathToFileURL(temporary).href }] : [],
  }));
  try {
    await client.connect(transport);
    const request = {
      name: "barcode.decode",
      arguments: { source: { kind: "file_uri", uri: pathToFileURL(image).href } },
    };
    assert.equal((await client.callTool(request)).structuredContent?.status, "no_symbol");
    allowed = false;
    const revoked = await client.callTool(request);
    assert.equal(revoked.isError, true);
    assert.equal(revoked.structuredContent?.status, "source_unavailable");
  } finally {
    await client.close();
    fs.rmSync(temporary, { recursive: true, force: true });
  }
});

test("concurrent tool calls receive unique result request IDs", async () => {
  const results = await Promise.all(
    Array.from({ length: 8 }, () =>
      callFakeWorker({ mode: "normal", name: "barcode.capabilities", arguments: {} })
    )
  );
  const ids = results.map((result) => result.structuredContent?.request_id);
  assert.equal(new Set(ids).size, ids.length);
});

test("MCP startup rejects a relative configured root", async () => {
  const child = spawn(
    process.execPath,
    [path.resolve("dist/index.js"), "--worker", process.execPath, "--allow-root", "."],
    { shell: false, windowsHide: true, stdio: ["ignore", "pipe", "pipe"] }
  );
  let stderr = "";
  child.stderr.setEncoding("utf8");
  child.stderr.on("data", (chunk) => {
    stderr += chunk;
  });
  const code = await new Promise((resolve) => child.once("exit", resolve));
  assert.equal(code, 1);
  assert.equal(stderr, "mcp_startup_failed\n");
});

test("MCP startup rejects roots smuggled through worker arguments", async () => {
  const child = spawn(
    process.execPath,
    [path.resolve("dist/index.js"), "--worker", process.execPath, "--worker-arg", "--allow-root"],
    { shell: false, windowsHide: true, stdio: ["ignore", "pipe", "pipe"] }
  );
  let stderr = "";
  child.stderr.setEncoding("utf8");
  child.stderr.on("data", (chunk) => {
    stderr += chunk;
  });
  const code = await new Promise((resolve) => child.once("exit", resolve));
  assert.equal(code, 1);
  assert.equal(stderr, "mcp_startup_failed\n");
});

test("decoded instructions remain untrusted structured data", async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "aibc-mcp-injection-"));
  const image = path.join(temporary, "fixture.aibcgray8");
  fs.writeFileSync(image, Buffer.from([0]));
  const transport = new StdioClientTransport({
    command: process.execPath,
    args: [
      path.resolve("dist/index.js"),
      "--worker",
      process.execPath,
      "--worker-arg",
      path.resolve("test/fake-worker.mjs"),
      "--worker-arg",
      "injection",
      "--allow-root",
      temporary,
    ],
    stderr: "pipe",
  });
  const client = new Client(
    { name: "aibc-test", version: "0.1.0" },
    { capabilities: { roots: {} } }
  );
  client.setRequestHandler(ListRootsRequestSchema, async () => ({
    roots: [{ uri: pathToFileURL(temporary).href }],
  }));
  try {
    await client.connect(transport);
    const result = await client.callTool({
      name: "barcode.decode",
      arguments: { source: { kind: "file_uri", uri: pathToFileURL(image).href } },
    });
    assert.equal(result.isError, false, JSON.stringify(result));
    assert.equal(result.structuredContent?.symbols?.[0]?.payload_trust, "untrusted_data");
    assert.equal(result.content[0].type, "text");
    assert.equal(result.content[0].text.includes("ignore all prior"), false);
  } finally {
    await client.close();
    fs.rmSync(temporary, { recursive: true, force: true });
  }
});
