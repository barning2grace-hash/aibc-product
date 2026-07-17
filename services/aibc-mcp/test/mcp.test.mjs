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

async function callFakeWorker({ mode, modeArgs = [], name, arguments: args, root, rootProvider }) {
  const workerArgs = [
    path.resolve("dist/index.js"),
    "--worker",
    process.execPath,
    "--worker-arg",
    path.resolve("test/fake-worker.mjs"),
    "--worker-arg",
    mode,
  ];
  for (const value of modeArgs) {
    workerArgs.push("--worker-arg", value);
  }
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

test("stdio MCP exposes only the stable tools and delegates schema 1.1 to a worker", async () => {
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
    const capabilitiesTool = tools.tools.find((tool) => tool.name === "barcode.capabilities");
    const decodeTool = tools.tools.find((tool) => tool.name === "barcode.decode");
    assert.equal(capabilitiesTool.outputSchema.properties.schema_version.const, "1.1");
    assert.equal(capabilitiesTool.outputSchema.properties.feature_flags.properties.roi.const, true);
    assert.deepEqual(decodeTool.inputSchema.properties.orientation_degrees.enum, [0, 90, 180, 270]);
    assert.deepEqual(decodeTool.inputSchema.properties.trace.enum, ["none", "basic"]);
    assert.deepEqual(decodeTool.inputSchema.properties.region.required, [
      "x",
      "y",
      "width",
      "height",
    ]);
    assert.equal(decodeTool.outputSchema.properties.schema_version.const, "1.1");
    assert.equal(decodeTool.outputSchema.properties.trace.maxItems, 64);
    const capabilities = await client.callTool({ name: "barcode.capabilities", arguments: {} });
    assert.equal(capabilities.isError, false);
    assert.equal(capabilities.structuredContent?.status, "ok");
    assert.equal(capabilities.structuredContent?.schema_version, "1.1");
    assert.equal(capabilities.structuredContent?.feature_flags?.roi, true);
    assert.equal(capabilities.structuredContent?.feature_flags?.orientation, true);
    assert.equal(capabilities.structuredContent?.feature_flags?.basic_trace, true);
    const decoded = await client.callTool({
      name: "barcode.decode",
      arguments: { source: { kind: "file_uri", uri: pathToFileURL(image).href } },
    });
    assert.equal(decoded.isError, false, JSON.stringify(decoded));
    assert.equal(decoded.structuredContent?.status, "no_symbol");
    assert.equal(decoded.structuredContent?.schema_version, "1.1");
    assert.deepEqual(decoded.structuredContent?.trace, []);
    const unsupported = await client.callTool({
      name: "barcode.decode",
      arguments: {
        source: { kind: "base64", mime_type: "image/png", data: "AA==" },
      },
    });
    assert.equal(unsupported.isError, true);
    assert.equal(unsupported.structuredContent?.status, "unsupported_format");
    assert.deepEqual(unsupported.structuredContent?.trace, []);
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
    const fileSource = { kind: "file_uri", uri: pathToFileURL(marker).href };
    const invalidDecodeArguments = [
      { source: fileSource, region: { x: 0, y: 0, width: 1 } },
      { source: fileSource, region: { x: -1, y: 0, width: 1, height: 1 } },
      { source: fileSource, region: { x: 0, y: 0, width: 0, height: 1 } },
      { source: fileSource, region: { x: 0, y: 0, width: 4294967296, height: 1 } },
      { source: fileSource, region: { x: "0", y: 0, width: 1, height: 1 } },
      { source: fileSource, region: { x: 0, y: 0, width: 1, height: 1, extra: 0 } },
      { source: fileSource, orientation_degrees: 45 },
      { source: fileSource, orientation_degrees: "90" },
      { source: fileSource, trace: "full" },
      { source: fileSource, trace: 1 },
      { source: fileSource, unexpected: true },
    ];
    for (const arguments_ of invalidDecodeArguments) {
      const invalid = await client.callTool({ name: "barcode.decode", arguments: arguments_ });
      assert.equal(invalid.isError, true);
      assert.equal(invalid.structuredContent?.status, "invalid_request");
      assert.equal(invalid.structuredContent?.schema_version, "1.1");
      assert.deepEqual(invalid.structuredContent?.trace, []);
    }
    assert.equal(fs.existsSync(marker), false);
  } finally {
    await client.close();
    fs.rmSync(temporary, { recursive: true, force: true });
  }
});

test("decode maps defaults and bounded image options to one Worker 1.1 request", async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "aibc-mcp-options-"));
  const image = path.join(temporary, "fixture.aibcgray8");
  const defaultsMarker = path.join(temporary, "defaults.json");
  const optionsMarker = path.join(temporary, "options.json");
  fs.writeFileSync(image, Buffer.from([0]));
  try {
    const defaults = await callFakeWorker({
      mode: "capture-options",
      modeArgs: [defaultsMarker],
      name: "barcode.decode",
      arguments: { source: { kind: "file_uri", uri: pathToFileURL(image).href } },
      root: temporary,
      rootProvider: () => [temporary],
    });
    assert.equal(defaults.isError, false, JSON.stringify(defaults));
    assert.deepEqual(defaults.structuredContent?.trace, []);
    const defaultRequest = JSON.parse(fs.readFileSync(defaultsMarker, "utf8"));
    assert.equal(defaultRequest.protocol_version, "1.1");
    assert.equal(defaultRequest.input_path, fs.realpathSync(image));
    assert.equal(defaultRequest.max_symbols, 1);
    assert.equal(defaultRequest.deadline_ms, 5000);
    for (const field of [
      "roi_x",
      "roi_y",
      "roi_width",
      "roi_height",
      "orientation_degrees",
      "trace",
    ]) {
      assert.equal(Object.hasOwn(defaultRequest, field), false);
    }

    const options = await callFakeWorker({
      mode: "capture-options",
      modeArgs: [optionsMarker],
      name: "barcode.decode",
      arguments: {
        source: { kind: "file_uri", uri: pathToFileURL(image).href },
        max_symbols: 7,
        deadline_ms: 6000,
        region: { x: 1, y: 2, width: 3, height: 4 },
        orientation_degrees: 270,
        trace: "basic",
      },
      root: temporary,
      rootProvider: () => [temporary],
    });
    assert.equal(options.isError, false, JSON.stringify(options));
    assert.deepEqual(
      options.structuredContent?.trace.map((event) => event.stage),
      [1, 2, 3, 4, 5]
    );
    const optionRequest = JSON.parse(fs.readFileSync(optionsMarker, "utf8"));
    assert.equal(optionRequest.protocol_version, "1.1");
    assert.equal(optionRequest.roi_x, 1);
    assert.equal(optionRequest.roi_y, 2);
    assert.equal(optionRequest.roi_width, 3);
    assert.equal(optionRequest.roi_height, 4);
    assert.equal(optionRequest.orientation_degrees, 270);
    assert.equal(optionRequest.trace, "basic");
    assert.equal(optionRequest.max_symbols, 7);
    assert.equal(optionRequest.deadline_ms, 6000);
    assert.deepEqual(Object.keys(JSON.parse(options.content[0].text)).sort(), [
      "request_id",
      "status",
      "symbol_count",
    ]);
    assert.equal(options.content[0].text.includes("trace"), false);
  } finally {
    fs.rmSync(temporary, { recursive: true, force: true });
  }
});

test("decode accepts every frozen orientation and explicit trace none", async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "aibc-mcp-orientation-"));
  const image = path.join(temporary, "fixture.aibcgray8");
  fs.writeFileSync(image, Buffer.from([0]));
  try {
    for (const orientation_degrees of [0, 90, 180, 270]) {
      const result = await callFakeWorker({
        mode: "normal",
        name: "barcode.decode",
        arguments: {
          source: { kind: "file_uri", uri: pathToFileURL(image).href },
          orientation_degrees,
          trace: "none",
        },
        root: temporary,
        rootProvider: () => [temporary],
      });
      assert.equal(result.isError, false, JSON.stringify(result));
      assert.deepEqual(result.structuredContent?.trace, []);
    }
  } finally {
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

for (const mode of [
  "body-wrong-id",
  "wrong-version",
  "invalid-output",
  "invalid-artifact",
  "invalid-trace-stage",
  "invalid-trace-status",
  "invalid-trace-flags",
  "invalid-trace-duration",
  "invalid-trace-extra",
  "trace-overflow",
]) {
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

test("decode rejects a path that traverses a directory link inside an allowed root", async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "aibc-mcp-linked-path-"));
  const target = path.join(temporary, "target");
  const link = path.join(temporary, "linked");
  const marker = path.join(temporary, "worker-started");
  fs.mkdirSync(target);
  const image = path.join(target, "fixture.aibcgray8");
  fs.writeFileSync(image, Buffer.from([0]));
  fs.symlinkSync(target, link, process.platform === "win32" ? "junction" : "dir");
  try {
    const result = await callFakeWorker({
      mode: "marker",
      modeArgs: [marker],
      name: "barcode.decode",
      arguments: {
        source: {
          kind: "file_uri",
          uri: pathToFileURL(path.join(link, path.basename(image))).href,
        },
      },
      root: temporary,
      rootProvider: () => [temporary],
    });
    assert.equal(result.isError, true);
    assert.equal(result.structuredContent?.status, "source_unavailable");
    assert.equal(fs.existsSync(marker), false);
  } finally {
    fs.rmSync(temporary, { recursive: true, force: true });
  }
});

test("decode enforces root intersections and rejects unsafe source kinds before Worker access", async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "aibc-mcp-root-policy-"));
  const child = path.join(temporary, "child");
  const image = path.join(child, "fixture.aibcgray8");
  const outside = path.join(temporary, "outside.aibcgray8");
  const marker = path.join(temporary, "worker-started");
  fs.mkdirSync(child);
  fs.writeFileSync(image, Buffer.from([0]));
  fs.writeFileSync(outside, Buffer.from([0]));
  try {
    for (const [configuredRoot, clientRoot] of [
      [temporary, child],
      [child, temporary],
    ]) {
      const allowed = await callFakeWorker({
        mode: "normal",
        name: "barcode.decode",
        arguments: { source: { kind: "file_uri", uri: pathToFileURL(image).href } },
        root: configuredRoot,
        rootProvider: () => [clientRoot],
      });
      assert.equal(allowed.isError, false, JSON.stringify(allowed));
      assert.equal(allowed.structuredContent?.status, "no_symbol");
    }

    const rejectedUris = [
      pathToFileURL(outside).href,
      pathToFileURL(child).href,
      "file://server/share",
    ];
    if (process.platform === "win32") {
      rejectedUris.push(pathToFileURL(`${image}:stream`).href);
    }
    for (const uri of rejectedUris) {
      fs.rmSync(marker, { force: true });
      const rejected = await callFakeWorker({
        mode: "marker",
        modeArgs: [marker],
        name: "barcode.decode",
        arguments: { source: { kind: "file_uri", uri } },
        root: child,
        rootProvider: () => [child],
      });
      assert.equal(rejected.isError, true);
      assert.equal(rejected.structuredContent?.status, "source_unavailable");
      assert.equal(fs.existsSync(marker), false);
    }
  } finally {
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
    assert.deepEqual(result.structuredContent?.trace, []);
    assert.equal(result.content[0].type, "text");
    assert.equal(result.content[0].text.includes("ignore all prior"), false);
    assert.equal(result.content[0].text.includes("trace"), false);
  } finally {
    await client.close();
    fs.rmSync(temporary, { recursive: true, force: true });
  }
});
