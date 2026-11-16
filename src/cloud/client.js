import { reactive } from "vue";

export const cloud = reactive({
  online: false,
  authenticated: false,
  needsSetup: false,
  state: null,
  pending: 0,
  syncing: false,
  error: "",
  storageError: "",
  growth: null,
  lastReply: null,
});
let csrf = "",
  database,
  timer,
  listener,
  started = false;

export function uniqueId() {
  const bytes = crypto.getRandomValues(new Uint8Array(16));
  return [...bytes]
    .map((value) => value.toString(16).padStart(2, "0"))
    .join("");
}

function openDB() {
  if (!database)
    database = new Promise((resolve, reject) => {
      const request = indexedDB.open("echo-cloud-v020", 1);
      request.onupgradeneeded = () => {
        request.result.createObjectStore("queue", { keyPath: "event_id" });
        request.result.createObjectStore("meta", { keyPath: "key" });
      };
      request.onsuccess = () => resolve(request.result);
      request.onerror = () =>
        reject(new Error("浏览器无法保存离线记录，请允许本地存储"));
    });
  return database;
}
async function storage(name, mode, operation) {
  const db = await openDB();
  return new Promise((resolve, reject) => {
    const tx = db.transaction(name, mode),
      request = operation(tx.objectStore(name));
    tx.oncomplete = () => resolve(request.result);
    tx.onerror = () =>
      reject(new Error("离线记录保存失败，请检查浏览器存储空间"));
    tx.onabort = tx.onerror;
  });
}
const meta = (key) => storage("meta", "readonly", (store) => store.get(key));
const saveMeta = (key, value) =>
  storage("meta", "readwrite", (store) => store.put({ key, value }));

export async function api(path, options = {}) {
  let response;
  try {
    response = await fetch("/api" + path, {
      credentials: "same-origin",
      ...options,
      headers: {
        "Content-Type": "application/json",
        "X-CSRF-Token": csrf,
        ...options.headers,
      },
      body:
        options.body === undefined ? undefined : JSON.stringify(options.body),
      signal: AbortSignal.timeout(50000),
    });
    cloud.online = true;
  } catch {
    cloud.online = false;
    throw new Error("暂时无法连接服务器，游戏可继续，经历会等待同步。");
  }
  const data = await response.json().catch(() => ({}));
  if (response.status === 401) cloud.authenticated = false;
  if (!response.ok) {
    const error = new Error(data.error || `服务暂不可用（${response.status}）`);
    error.status = response.status;
    throw error;
  }
  return data;
}
export async function refreshState() {
  if (!cloud.authenticated) return;
  const state = await api("/state");
  cloud.state = state;
  await saveMeta("state", state).catch(() => {});
  return state;
}
export async function login(password) {
  const result = await api("/login", { method: "POST", body: { password } });
  csrf = result.csrf;
  cloud.authenticated = true;
  cloud.error = "";
  await refreshState();
  void flushQueue();
}
export async function logout() {
  await api("/logout", { method: "POST", body: {} });
  csrf = "";
  cloud.authenticated = false;
  cloud.state = null;
  await storage("meta", "readwrite", (store) => store.delete("state"));
}
export async function enqueue(event) {
  try {
    const existing = await storage("queue", "readonly", (store) =>
      store.get(event.event_id),
    );
    if (!existing)
      await storage("queue", "readwrite", (store) =>
        store.put({
          event_id: event.event_id,
          event,
          queued_at: Date.now(),
          attempts: 0,
          next: 0,
        }),
      );
    cloud.pending = (
      await storage("queue", "readonly", (store) => store.getAll())
    ).length;
    void flushQueue();
  } catch (error) {
    cloud.storageError = error.message;
    throw error;
  }
}
export function queueGame(eventId, run) {
  return enqueue({
    event_id: eventId,
    event_type: "game_completed",
    game_id: "LIGHTBOUND",
    result: run.completed ? "WIN" : "ABANDON",
    duration_ms: Math.round(run.seconds * 1000),
    actions: { shadow_gate_used: run.usedDoor, movement_count: run.moves },
  });
}
export async function notifyReply(result) {
  cloud.lastReply = result;
  if (
    result.level_changes?.length &&
    !(await meta("notice-" + result.event_id))
  ) {
    await saveMeta("notice-" + result.event_id, true);
    cloud.growth = result.level_changes.at(-1);
    setTimeout(() => {
      cloud.growth = null;
    }, 7000);
  }
  listener?.(result);
}
export async function retryReply(eventId) {
  const result = await api(`/events/${eventId}/response`, {
    method: "POST",
    body: {},
  });
  await notifyReply(result);
  await refreshState();
  return result;
}
export async function flushQueue(force = false) {
  if (cloud.syncing || !cloud.authenticated) return;
  cloud.syncing = true;
  try {
    const items = await storage("queue", "readonly", (store) => store.getAll());
    items.sort((a, b) => (a.queued_at || 0) - (b.queued_at || 0));
    for (const item of items) {
      if (!force && item.next > Date.now()) continue;
      try {
        const result = await api("/events", {
          method: "POST",
          body: item.event,
        });
        // Keep the record until an acknowledged server result has been saved locally.
        await saveMeta("reply-" + result.event_id, result);
        await notifyReply(result);
        await storage("queue", "readwrite", (store) =>
          store.delete(item.event_id),
        );
        cloud.error = "";
      } catch (error) {
        item.attempts++;
        item.next =
          Date.now() + Math.min(300000, 5000 * 2 ** Math.min(6, item.attempts));
        item.lastError = error.message;
        await storage("queue", "readwrite", (store) => store.put(item));
        cloud.error = error.message;
        if (!cloud.online || !cloud.authenticated) break;
      }
    }
    cloud.pending = (
      await storage("queue", "readonly", (store) => store.getAll())
    ).length;
    if (cloud.online) await refreshState();
  } catch (error) {
    cloud.error = error.message;
  } finally {
    cloud.syncing = false;
  }
}
async function probe() {
  try {
    const auth = await api("/auth");
    csrf = auth.csrf || "";
    cloud.authenticated = auth.authenticated;
    cloud.needsSetup = auth.needs_setup;
    if (auth.authenticated) {
      await refreshState();
      await flushQueue();
    }
  } catch (error) {
    cloud.error = error.message;
  }
}
export async function initCloud(onReply) {
  listener = onReply;
  if (started) return;
  started = true;
  try {
    cloud.state = (await meta("state"))?.value || null;
    cloud.pending = (
      await storage("queue", "readonly", (store) => store.getAll())
    ).length;
  } catch (error) {
    cloud.storageError = error.message;
  }
  await probe();
  timer = setInterval(() => {
    if (!cloud.online || !cloud.authenticated) void probe();
    else void flushQueue();
  }, 10000);
  window.addEventListener("online", reconnect);
}
function reconnect() {
  void probe().then(() => flushQueue(true));
}
export function stopCloud() {
  clearInterval(timer);
  window.removeEventListener("online", reconnect);
  started = false;
}
