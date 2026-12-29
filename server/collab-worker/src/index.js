// Relais sans serveur Orpheus pour les playlists collaboratives (Cloudflare Workers + KV).
// Zéro dépendance externe. Le jeton d'édition n'est jamais stocké en clair (SHA-256 uniquement).

const MAX_TRACKS = 500;
const MAX_NAME = 120;
const MAX_MEMBER = 40;
const MAX_MEMBERS = 50;
const MAX_RECENT_OPS = 200;
const MAX_BODY_BYTES = 256 * 1024;
const YT_ID_RE = /^[A-Za-z0-9_-]{11}$/;
const PLAYLIST_ID_RE = /^[a-z0-9]{8,24}$/;

const CORS_HEADERS = {
  "Access-Control-Allow-Origin": "*",
  "Access-Control-Allow-Methods": "GET, POST, OPTIONS",
  "Access-Control-Allow-Headers": "Authorization, Content-Type",
  "Access-Control-Max-Age": "86400",
};

function jsonResponse(data, status = 200, extraHeaders = {}) {
  return new Response(JSON.stringify(data), {
    status,
    headers: {
      "Content-Type": "application/json; charset=utf-8",
      "X-Content-Type-Options": "nosniff",
      "Cache-Control": "no-store",
      ...CORS_HEADERS,
      ...extraHeaders,
    },
  });
}

function escapeHtml(raw) {
  return String(raw || "")
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;")
    .replace(/'/g, "&#39;");
}

function clip(value, max) {
  return String(value ?? "").replace(/\s+/g, " ").trim().slice(0, max);
}

function randomHex(byteCount) {
  const bytes = new Uint8Array(byteCount);
  crypto.getRandomValues(bytes);
  return Array.from(bytes, (b) => b.toString(16).padStart(2, "0")).join("");
}

function randomId(length = 12) {
  const alphabet = "abcdefghijklmnopqrstuvwxyz0123456789";
  const bytes = new Uint8Array(length);
  crypto.getRandomValues(bytes);
  let out = "";
  for (let i = 0; i < length; i++) {
    out += alphabet[bytes[i] % alphabet.length];
  }
  return out;
}

async function sha256Hex(text) {
  const encoded = new TextEncoder().encode(text);
  const digest = await crypto.subtle.digest("SHA-256", encoded);
  return Array.from(new Uint8Array(digest), (b) => b.toString(16).padStart(2, "0")).join("");
}

function constantTimeEqual(a, b) {
  if (typeof a !== "string" || typeof b !== "string" || a.length !== b.length) {
    return false;
  }
  let diff = 0;
  for (let i = 0; i < a.length; i++) {
    diff |= a.charCodeAt(i) ^ b.charCodeAt(i);
  }
  return diff === 0;
}

function bearerToken(request) {
  const header = request.headers.get("Authorization") || "";
  if (!header.toLowerCase().startsWith("bearer ")) {
    return "";
  }
  return header.slice(7).trim();
}

function sanitizeTrack(raw, defaultAuthor = "") {
  if (!raw || typeof raw !== "object") {
    return null;
  }
  const ytId = String(raw.ytId || raw.yt || "").trim();
  if (!YT_ID_RE.test(ytId)) {
    return null;
  }
  const title = clip(raw.title || ytId, 200);
  const artist = clip(raw.artist || "", 200);
  const album = clip(raw.album || "", 200);
  const rawThumb = String(raw.thumbnail || raw.thumb || "").trim();
  const thumbnail = rawThumb.startsWith("https://") ? rawThumb.slice(0, 600) : "";
  const rawDur = Number(raw.duration);
  const duration = Number.isFinite(rawDur) && rawDur > 0 ? Math.min(rawDur, 86400) : 0;
  const addedBy = clip(raw.addedBy || raw.by || defaultAuthor, MAX_MEMBER);
  const rawAddedAt = Number(raw.addedAt);
  const addedAt = Number.isFinite(rawAddedAt) && rawAddedAt > 0
    ? Math.floor(rawAddedAt)
    : Math.floor(Date.now() / 1000);
  return { ytId, title, artist, album, duration, thumbnail, addedBy, addedAt };
}

function addMemberUnique(members, name) {
  const clean = clip(name, MAX_MEMBER);
  if (!clean) {
    return false;
  }
  const folded = clean.toLowerCase();
  if (members.some((m) => m.toLowerCase() === folded)) {
    return false;
  }
  if (members.length >= MAX_MEMBERS) {
    return false;
  }
  members.push(clean);
  return true;
}

function publicPlaylist(record) {
  return {
    id: record.id,
    name: record.name,
    version: record.version,
    members: record.members,
    tracks: record.tracks,
    createdAt: record.createdAt,
    updatedAt: record.updatedAt,
  };
}

async function readJsonBody(request) {
  const len = Number(request.headers.get("Content-Length") || 0);
  if (len > MAX_BODY_BYTES) {
    return { error: "payload too large", status: 413 };
  }
  const text = await request.text();
  if (text.length > MAX_BODY_BYTES) {
    return { error: "payload too large", status: 413 };
  }
  if (!text.trim()) {
    return { data: {} };
  }
  try {
    const data = JSON.parse(text);
    if (!data || typeof data !== "object" || Array.isArray(data)) {
      return { error: "expected JSON object", status: 400 };
    }
    return { data };
  } catch {
    return { error: "invalid JSON", status: 400 };
  }
}

async function loadRecord(env, id) {
  if (!PLAYLIST_ID_RE.test(id)) {
    return null;
  }
  const raw = await env.PLAYLISTS.get(`pl:${id}`);
  if (!raw) {
    return null;
  }
  try {
    return JSON.parse(raw);
  } catch {
    return null;
  }
}

function renderJoinPage(origin, id, playlistName) {
  const safeId = escapeHtml(id);
  const safeOrigin = escapeHtml(origin);
  const safeName = escapeHtml(playlistName || "Playlist collaborative");
  const html = `<!doctype html>
<html lang="fr">
<head>
  <meta charset="utf-8" />
  <meta name="viewport" content="width=device-width,initial-scale=1" />
  <title>${safeName} — Orpheus</title>
  <style>
    :root { color-scheme: dark; }
    * { box-sizing: border-box; }
    body {
      margin: 0;
      min-height: 100vh;
      display: flex;
      align-items: center;
      justify-content: center;
      padding: 24px;
      background: #121212;
      color: #ffffff;
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
    }
    .card {
      width: 100%;
      max-width: 420px;
      background: #1f1f1f;
      border: 1px solid #2e2e2e;
      border-radius: 18px;
      padding: 28px 24px;
      text-align: center;
      box-shadow: 0 18px 48px rgba(0, 0, 0, 0.45);
    }
    .badge {
      display: inline-block;
      background: #1e3a28;
      color: #1ed760;
      font-size: 12px;
      font-weight: 700;
      padding: 5px 12px;
      border-radius: 999px;
      margin-bottom: 14px;
    }
    h1 {
      margin: 0 0 10px;
      font-size: 24px;
      line-height: 1.25;
      word-break: break-word;
    }
    p {
      margin: 0 0 22px;
      color: #b3b3b3;
      font-size: 14px;
      line-height: 1.5;
    }
    .btn {
      display: block;
      width: 100%;
      border: 0;
      border-radius: 999px;
      padding: 14px 20px;
      font-size: 15px;
      font-weight: 700;
      cursor: pointer;
      text-decoration: none;
      margin-bottom: 10px;
    }
    .btn-primary {
      background: #1ed760;
      color: #000000;
    }
    .btn-secondary {
      background: #2a2a2a;
      color: #ffffff;
    }
    .note {
      margin-top: 12px;
      font-size: 12px;
      color: #8a8a8a;
      min-height: 18px;
    }
  </style>
</head>
<body>
  <main class="card">
    <div class="badge">Playlist collaborative Orpheus</div>
    <h1>${safeName}</h1>
    <p>Rejoignez cette playlist partagée pour ajouter, réorganiser et écouter des morceaux ensemble.</p>
    <a id="openBtn" class="btn btn-primary" href="orpheus://collab">Ouvrir dans Orpheus</a>
    <button id="copyBtn" class="btn btn-secondary" type="button">Copier le lien d'invitation</button>
    <div id="status" class="note"></div>
  </main>
  <script>
    (function () {
      var id = ${JSON.stringify(id)};
      var relay = ${JSON.stringify(origin)};
      var token = (window.location.hash || "").replace(/^#/, "").trim();
      var openBtn = document.getElementById("openBtn");
      var copyBtn = document.getElementById("copyBtn");
      var status = document.getElementById("status");
      if (token) {
        var deepLink = "orpheus://collab?id=" + encodeURIComponent(id)
          + "&token=" + encodeURIComponent(token)
          + "&relay=" + encodeURIComponent(relay);
        openBtn.href = deepLink;
      } else {
        status.textContent = "Jeton d'invitation manquant dans l'URL (#…).";
      }
      copyBtn.addEventListener("click", function () {
        var text = window.location.href;
        if (navigator.clipboard && navigator.clipboard.writeText) {
          navigator.clipboard.writeText(text).then(function () {
            status.textContent = "Lien copié. Collez-le dans Orpheus → + → Playlist collaborative → Rejoindre.";
          }).catch(function () {
            status.textContent = text;
          });
        } else {
          status.textContent = text;
        }
      });
    })();
  </script>
</body>
</html>`;
  return new Response(html, {
    status: 200,
    headers: {
      "Content-Type": "text/html; charset=utf-8",
      "Cache-Control": "no-store",
      "X-Content-Type-Options": "nosniff",
      "X-Frame-Options": "DENY",
      "Content-Security-Policy": "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; base-uri 'none'; frame-ancestors 'none'",
      "Referrer-Policy": "no-referrer",
      "X-Orpheus-Relay": safeOrigin,
      "X-Orpheus-Playlist": safeId,
    },
  });
}

export async function handleRequest(request, env) {
  if (!env || !env.PLAYLISTS) {
    return jsonResponse({ error: "KV binding PLAYLISTS missing" }, 500);
  }
  if (request.method === "OPTIONS") {
    return new Response(null, { status: 204, headers: CORS_HEADERS });
  }

  const url = new URL(request.url);
  const path = url.pathname.replace(/\/+$/, "") || "/";

  if (request.method === "GET" && path === "/health") {
    return jsonResponse({ ok: true, service: "orpheus-collab" });
  }

  // Page d'invitation publique (le jeton reste côté navigateur dans le fragment #…).
  const joinMatch = path.match(/^\/join\/([a-z0-9]{8,24})$/);
  if (request.method === "GET" && joinMatch) {
    const id = joinMatch[1];
    const record = await loadRecord(env, id);
    if (!record) {
      return renderJoinPage(url.origin, id, "Playlist introuvable");
    }
    return renderJoinPage(url.origin, id, record.name);
  }

  // Création d'une playlist collaborative
  if (request.method === "POST" && path === "/api/playlists") {
    const parsed = await readJsonBody(request);
    if (parsed.error) {
      return jsonResponse({ error: parsed.error }, parsed.status);
    }
    const body = parsed.data;
    const name = clip(body.name, MAX_NAME);
    if (!name) {
      return jsonResponse({ error: "name required" }, 400);
    }
    const member = clip(body.member, MAX_MEMBER);
    const now = Math.floor(Date.now() / 1000);
    const id = randomId(12);
    const token = randomHex(16);
    const tokenHash = await sha256Hex(token);

    const tracks = [];
    const seen = new Set();
    if (Array.isArray(body.tracks)) {
      for (const raw of body.tracks) {
        if (tracks.length >= MAX_TRACKS) break;
        const clean = sanitizeTrack(raw, member);
        if (!clean || seen.has(clean.ytId)) continue;
        seen.add(clean.ytId);
        tracks.push(clean);
      }
    }

    const members = [];
    if (member) {
      addMemberUnique(members, member);
    }

    const record = {
      id,
      name,
      tokenHash,
      version: 1,
      members,
      tracks,
      recentOpIds: [],
      createdAt: now,
      updatedAt: now,
    };
    await env.PLAYLISTS.put(`pl:${id}`, JSON.stringify(record));
    return jsonResponse({ id, token, playlist: publicPlaylist(record) }, 201);
  }

  // Lecture d'une playlist
  const getMatch = path.match(/^\/api\/playlists\/([a-z0-9]{8,24})$/);
  if (request.method === "GET" && getMatch) {
    const id = getMatch[1];
    const token = bearerToken(request);
    if (!token) {
      return jsonResponse({ error: "missing bearer token" }, 401);
    }
    const record = await loadRecord(env, id);
    if (!record) {
      return jsonResponse({ error: "playlist not found" }, 404);
    }
    const providedHash = await sha256Hex(token);
    if (!constantTimeEqual(providedHash, record.tokenHash)) {
      return jsonResponse({ error: "invalid token" }, 403);
    }
    const sinceRaw = url.searchParams.get("sinceVersion");
    if (sinceRaw !== null && sinceRaw !== "") {
      const since = Number(sinceRaw);
      if (Number.isFinite(since) && since >= record.version) {
        return new Response(null, { status: 304, headers: CORS_HEADERS });
      }
    }
    return jsonResponse({ playlist: publicPlaylist(record) });
  }

  // Application atomique d'opérations (avec déduplication d'opId pour le hors-ligne)
  const opsMatch = path.match(/^\/api\/playlists\/([a-z0-9]{8,24})\/ops$/);
  if (request.method === "POST" && opsMatch) {
    const id = opsMatch[1];
    const token = bearerToken(request);
    if (!token) {
      return jsonResponse({ error: "missing bearer token" }, 401);
    }
    const record = await loadRecord(env, id);
    if (!record) {
      return jsonResponse({ error: "playlist not found" }, 404);
    }
    const providedHash = await sha256Hex(token);
    if (!constantTimeEqual(providedHash, record.tokenHash)) {
      return jsonResponse({ error: "invalid token" }, 403);
    }

    const parsed = await readJsonBody(request);
    if (parsed.error) {
      return jsonResponse({ error: parsed.error }, parsed.status);
    }
    const body = parsed.data;
    const ops = Array.isArray(body.ops) ? body.ops : [];
    if (ops.length === 0) {
      return jsonResponse({ playlist: publicPlaylist(record) });
    }
    const actor = clip(body.member, MAX_MEMBER);
    const seenOps = new Set(Array.isArray(record.recentOpIds) ? record.recentOpIds : []);
    let mutated = false;
    let rejectedTrackCount = 0;

    for (const op of ops) {
      if (!op || typeof op !== "object") continue;
      const opId = clip(op.opId, 64);
      if (opId && seenOps.has(opId)) {
        continue;
      }
      const type = String(op.type || "").trim();
      const author = clip(op.member || actor, MAX_MEMBER);

      if (type === "join") {
        if (addMemberUnique(record.members, author)) {
          mutated = true;
        }
      } else if (type === "add") {
        const clean = sanitizeTrack(op.track || op, author);
        if (!clean) {
          rejectedTrackCount++;
          continue;
        }
        if (author) {
          addMemberUnique(record.members, author);
        }
        if (!record.tracks.some((t) => t.ytId === clean.ytId) && record.tracks.length < MAX_TRACKS) {
          record.tracks.push(clean);
          mutated = true;
        }
      } else if (type === "remove") {
        const ytId = String(op.ytId || "").trim();
        if (!YT_ID_RE.test(ytId)) {
          rejectedTrackCount++;
          continue;
        }
        const before = record.tracks.length;
        record.tracks = record.tracks.filter((t) => t.ytId !== ytId);
        if (record.tracks.length !== before) {
          mutated = true;
        }
      } else if (type === "move") {
        const ytId = String(op.ytId || "").trim();
        const from = record.tracks.findIndex((t) => t.ytId === ytId);
        if (from >= 0 && record.tracks.length > 1) {
          const rawTo = Math.floor(Number(op.toIndex));
          if (Number.isFinite(rawTo)) {
            const to = Math.max(0, Math.min(record.tracks.length - 1, rawTo));
            if (to !== from) {
              const [moved] = record.tracks.splice(from, 1);
              record.tracks.splice(to, 0, moved);
              mutated = true;
            }
          }
        }
      } else if (type === "rename") {
        const nextName = clip(op.name, MAX_NAME);
        if (nextName && nextName !== record.name) {
          record.name = nextName;
          mutated = true;
        }
      } else {
        continue;
      }

      if (opId) {
        seenOps.add(opId);
        record.recentOpIds.push(opId);
      }
    }

    if (rejectedTrackCount > 0 && ops.length === rejectedTrackCount) {
      return jsonResponse({ error: "invalid ytId" }, 400);
    }

    if (record.recentOpIds.length > MAX_RECENT_OPS) {
      record.recentOpIds = record.recentOpIds.slice(-MAX_RECENT_OPS);
    }

    if (mutated) {
      record.version += 1;
      record.updatedAt = Math.floor(Date.now() / 1000);
      await env.PLAYLISTS.put(`pl:${id}`, JSON.stringify(record));
    }
    return jsonResponse({ playlist: publicPlaylist(record) });
  }

  return jsonResponse({ error: "not found" }, 404);
}

export default {
  fetch: handleRequest,
};
