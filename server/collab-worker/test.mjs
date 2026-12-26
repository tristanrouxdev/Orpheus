import assert from "node:assert/strict";
import test from "node:test";
import { handleRequest } from "./src/index.js";

function makeEnv() {
  const store = new Map();
  return {
    store,
    PLAYLISTS: {
      async get(key) {
        return store.has(key) ? store.get(key) : null;
      },
      async put(key, value) {
        store.set(key, String(value));
      },
    },
  };
}

async function call(env, method, path, { token, body } = {}) {
  const headers = { "Content-Type": "application/json" };
  if (token) headers.Authorization = `Bearer ${token}`;
  const req = new Request(`https://orpheus-collab.example${path}`, {
    method,
    headers,
    body: body !== undefined ? JSON.stringify(body) : undefined,
  });
  return handleRequest(req, env);
}

test("health endpoint", async () => {
  const env = makeEnv();
  const res = await call(env, "GET", "/health");
  assert.equal(res.status, 200);
  const data = await res.json();
  assert.equal(data.ok, true);
  assert.equal(data.service, "orpheus-collab");
});

test("create, auth check, and sinceVersion 304", async () => {
  const env = makeEnv();
  const createRes = await call(env, "POST", "/api/playlists", {
    body: {
      name: "Roadtrip",
      member: "Alice",
      tracks: [
        { ytId: "dQw4w9WgXcQ", title: "Never Gonna Give You Up", artist: "Rick Astley", duration: 213 },
      ],
    },
  });
  assert.equal(createRes.status, 201);
  const created = await createRes.json();
  assert.ok(created.id);
  assert.ok(created.token);
  assert.equal(created.playlist.tokenHash, undefined);
  assert.equal(created.playlist.version, 1);
  assert.deepEqual(created.playlist.members, ["Alice"]);
  assert.equal(created.playlist.tracks.length, 1);

  const stored = JSON.parse(env.store.get(`pl:${created.id}`));
  assert.notEqual(stored.tokenHash, created.token);

  const noAuth = await call(env, "GET", `/api/playlists/${created.id}`);
  assert.equal(noAuth.status, 401);

  const badAuth = await call(env, "GET", `/api/playlists/${created.id}`, { token: "wrong" });
  assert.equal(badAuth.status, 403);

  const notMod = await call(env, "GET", `/api/playlists/${created.id}?sinceVersion=1`, { token: created.token });
  assert.equal(notMod.status, 304);

  const okGet = await call(env, "GET", `/api/playlists/${created.id}?sinceVersion=0`, { token: created.token });
  assert.equal(okGet.status, 200);
  const body = await okGet.json();
  assert.equal(body.playlist.name, "Roadtrip");
});

test("add, remove, move, rename, join, idempotent opId replay, and concurrent adds", async () => {
  const env = makeEnv();
  const createRes = await call(env, "POST", "/api/playlists", {
    body: { name: "Soirée", member: "Alice", tracks: [] },
  });
  const { id, token } = await createRes.json();

  // Join + add from Bob
  const bobRes = await call(env, "POST", `/api/playlists/${id}/ops`, {
    token,
    body: {
      member: "Bob",
      ops: [
        { opId: "op-join-bob", type: "join", member: "Bob" },
        { opId: "op-add-1", type: "add", track: { ytId: "aaaaaaaaaaa", title: "Track A", artist: "Artist 1" } },
      ],
    },
  });
  assert.equal(bobRes.status, 200);
  const afterBob = (await bobRes.json()).playlist;
  assert.deepEqual(afterBob.members, ["Alice", "Bob"]);
  assert.equal(afterBob.tracks.length, 1);
  assert.equal(afterBob.tracks[0].addedBy, "Bob");
  const versionAfterBob = afterBob.version;

  // Replay exact same opId — must be idempotent
  const replayRes = await call(env, "POST", `/api/playlists/${id}/ops`, {
    token,
    body: {
      member: "Bob",
      ops: [
        { opId: "op-add-1", type: "add", track: { ytId: "aaaaaaaaaaa", title: "Track A", artist: "Artist 1" } },
      ],
    },
  });
  const afterReplay = (await replayRes.json()).playlist;
  assert.equal(afterReplay.version, versionAfterBob);
  assert.equal(afterReplay.tracks.length, 1);

  // Offline add from Charlie + move + rename
  const charlieRes = await call(env, "POST", `/api/playlists/${id}/ops`, {
    token,
    body: {
      member: "Charlie",
      ops: [
        { opId: "op-add-2", type: "add", track: { ytId: "bbbbbbbbbbb", title: "Track B", artist: "Artist 2" } },
        { opId: "op-move-1", type: "move", ytId: "bbbbbbbbbbb", toIndex: 0 },
        { opId: "op-rename-1", type: "rename", name: "Soirée 2027" },
      ],
    },
  });
  const afterCharlie = (await charlieRes.json()).playlist;
  assert.equal(afterCharlie.name, "Soirée 2027");
  assert.deepEqual(afterCharlie.tracks.map((t) => t.ytId), ["bbbbbbbbbbb", "aaaaaaaaaaa"]);

  // Remove track A
  const rmRes = await call(env, "POST", `/api/playlists/${id}/ops`, {
    token,
    body: {
      member: "Alice",
      ops: [{ opId: "op-rm-1", type: "remove", ytId: "aaaaaaaaaaa" }],
    },
  });
  const afterRm = (await rmRes.json()).playlist;
  assert.deepEqual(afterRm.tracks.map((t) => t.ytId), ["bbbbbbbbbbb"]);

  // Reject invalid ytId
  const badYt = await call(env, "POST", `/api/playlists/${id}/ops`, {
    token,
    body: {
      member: "Alice",
      ops: [{ opId: "op-bad", type: "add", track: { ytId: "local_123", title: "Bad" } }],
    },
  });
  assert.equal(badYt.status, 400);
});

test("join landing page renders safely", async () => {
  const env = makeEnv();
  const createRes = await call(env, "POST", "/api/playlists", {
    body: { name: "Mix <Amis>", member: "Alice", tracks: [] },
  });
  const { id, token } = await createRes.json();
  const res = await handleRequest(new Request(`https://orpheus-collab.example/join/${id}`), env);
  assert.equal(res.status, 200);
  const html = await res.text();
  assert.match(html, /Mix &lt;Amis&gt;/);
  assert.match(html, /orpheus:\/\/collab/);
  assert.ok(!html.includes(token));
});
