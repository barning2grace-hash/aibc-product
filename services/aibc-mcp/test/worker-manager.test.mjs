import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";

import { WorkerDeadlineError, WorkerManager } from "../dist/worker-manager.js";

const fakeWorker = path.resolve("test/fake-worker.mjs");

function request(manager, id = "request-1", timeout = 1000) {
  return manager.request(
    { protocol_version: "1.0", request_id: id, method: "capabilities" },
    id,
    timeout
  );
}

for (const mode of ["crash", "malformed", "invalid-utf8", "oversize", "wrong-id", "multiline"]) {
  test(`WorkerManager rejects ${mode} worker output`, async () => {
    const manager = new WorkerManager(process.execPath, [fakeWorker, mode]);
    try {
      await assert.rejects(request(manager, "request-1", 5000));
    } finally {
      await manager.close();
    }
  });
}

test("WorkerManager accepts an exact-limit response line", async () => {
  const manager = new WorkerManager(process.execPath, [fakeWorker, "exact-limit"]);
  try {
    assert.equal((await request(manager, "request-1", 5000)).request_id, "request-1");
  } finally {
    await manager.close();
  }
});

test("WorkerManager deadline includes queue time and does not send expired work", async () => {
  const manager = new WorkerManager(process.execPath, [fakeWorker, "delay-first"]);
  try {
    const first = request(manager, "request-1", 1000);
    const queued = request(manager, "request-2", 50);
    assert.equal((await first).request_id, "request-1");
    await assert.rejects(queued, WorkerDeadlineError);
    assert.equal((await request(manager, "request-3", 1000)).request_id, "request-3");
  } finally {
    await manager.close();
  }
});

test("WorkerManager isolates an exited worker generation before restart", async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "aibc-worker-generation-"));
  const marker = path.join(temporary, "first-timeout");
  const manager = new WorkerManager(process.execPath, [fakeWorker, "timeout-once", marker]);
  try {
    // Allow a cold child to consume the first request before the fixture deliberately times out.
    await assert.rejects(request(manager, "request-1", 500), WorkerDeadlineError);
    assert.equal((await request(manager, "request-2", 1000)).request_id, "request-2");
  } finally {
    await manager.close();
    fs.rmSync(temporary, { recursive: true, force: true });
  }
});

test("WorkerManager suppresses untrusted worker stderr", async () => {
  const manager = new WorkerManager(process.execPath, [fakeWorker, "stderr-payload"]);
  const originalWrite = process.stderr.write;
  let captured = "";
  process.stderr.write = (chunk) => {
    captured += String(chunk);
    return true;
  };
  try {
    await request(manager);
  } finally {
    process.stderr.write = originalWrite;
    await manager.close();
  }
  assert.equal(captured.includes("SECRET_PAYLOAD_MARKER"), false);
});

test("WorkerManager requests a clean shutdown", async () => {
  const temporary = fs.mkdtempSync(path.join(os.tmpdir(), "aibc-worker-shutdown-"));
  const marker = path.join(temporary, "shutdown");
  const manager = new WorkerManager(process.execPath, [fakeWorker, "shutdown-marker", marker]);
  try {
    await request(manager);
    await manager.close();
    assert.equal(fs.readFileSync(marker, "utf8"), "shutdown");
  } finally {
    await manager.close();
    fs.rmSync(temporary, { recursive: true, force: true });
  }
});

test("WorkerManager does not inherit executable or loader search paths", async () => {
  const manager = new WorkerManager(process.execPath, [fakeWorker, "env-probe"]);
  process.env.AIBC_TEST_SECRET_ENV = "must-not-propagate";
  try {
    assert.equal((await request(manager)).type, "result");
  } finally {
    delete process.env.AIBC_TEST_SECRET_ENV;
    await manager.close();
  }
});
