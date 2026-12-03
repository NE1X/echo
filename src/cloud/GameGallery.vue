<script setup>
import { computed, onMounted, onUnmounted, ref } from "vue";
import { api } from "./client.js";
defineProps({ awake: Boolean });
defineEmits(["play"]);
const games = ref([]),
  history = ref([]),
  sessions = ref([]),
  devices = ref([]),
  error = ref(""),
  loading = ref(true),
  selected = ref("GRAVITY_SHIFT"),
  pairCode = ref(""),
  expiry = ref(0),
  now = ref(Date.now()),
  busy = ref(false);
const detail = computed(() =>
  games.value.find((g) => g.game_id === selected.value),
);
const date = (v) =>
  v
    ? new Date(
        typeof v === "number"
          ? v * 1000
          : v.replace(" ", "T") +
              (v.includes("Z") || /[+-]\d\d:\d\d$/.test(v) ? "" : "Z"),
      ).toLocaleString("zh-CN")
    : "尚未收到";
async function load() {
  try {
    const [catalog, hardware] = await Promise.all([
      api("/games/catalog"),
      api("/devices"),
    ]);
    games.value = catalog.games;
    history.value = catalog.history;
    sessions.value = catalog.sessions;
    devices.value = hardware.devices;
    error.value = "";
  } catch (e) {
    error.value = e.message;
  } finally {
    loading.value = false;
  }
}
async function pair() {
  busy.value = true;
  try {
    const r = await api("/devices/pairing-code", { method: "POST" });
    pairCode.value = r.code;
    expiry.value = Date.now() + r.expires_in * 1000;
  } catch (e) {
    error.value = e.message;
  } finally {
    busy.value = false;
  }
}
async function revoke(id) {
  busy.value = true;
  try {
    await api(`/devices/${id}/revoke`, { method: "POST" });
    await load();
  } catch (e) {
    error.value = e.message;
  } finally {
    busy.value = false;
  }
}
let poll, clock;
onMounted(() => {
  load();
  poll = setInterval(load, 30000);
  clock = setInterval(() => (now.value = Date.now()), 1000);
});
onUnmounted(() => {
  clearInterval(poll);
  clearInterval(clock);
});
const online = (d) =>
  !d.revoked_at && d.last_seen && now.value / 1000 - d.last_seen < 90;
</script>
<template>
  <div class="gallery">
    <div class="gallery-title">
      <div>
        <span class="eyebrow">ECHO / FIELD ARCHIVE</span>
        <h2>一起探索的世界</h2>
      </div>
      <button @click="load">刷新</button>
    </div>
    <p v-if="error" role="alert" class="archive-error">
      {{ error }} <button @click="load">重试</button>
    </p>
    <p v-if="loading">正在读取云端档案…</p>
    <div class="game-shelf">
      <article v-for="g in games" :key="g.game_id" class="archive-card">
        <img
          :src="g.cover"
          :alt="g.name + ' 游戏封面'"
          width="480"
          height="240"
        />
        <div class="card-copy">
          <span class="eyebrow"
            >{{ g.platform }} ·
            {{ g.unlocked ? "已解锁" : "好感度 20 解锁" }}</span
          >
          <h3>{{ g.name }}</h3>
          <p>{{ g.subtitle }} · {{ g.description }}</p>
          <p>
            {{
              g.game_id === "GRAVITY_SHIFT"
                ? `${g.completed_levels} / 5 个区域已恢复`
                : g.completed
                  ? "已找到出口"
                  : "等待第一次探索"
            }}
          </p>
          <button @click="selected = g.game_id">查看档案</button>
          <button
            v-if="g.game_id === 'LIGHTBOUND'"
            :disabled="!awake"
            @click="$emit('play')"
          >
            {{ awake ? "开始探索 ↗" : "正在唤醒…" }}
          </button>
          <small v-else>在 Wio Terminal 上游玩</small>
        </div>
      </article>
    </div>
    <section v-if="detail" class="archive-panel">
      <span class="eyebrow">{{ detail.subtitle }} / GAME DETAILS</span>
      <h3>{{ detail.name }}</h3>
      <p>{{ detail.description }}</p>
      <template v-if="detail.game_id === 'GRAVITY_SHIFT'">
        <p>
          完成 {{ detail.completed_levels }} / 5 · 总时间
          {{ (detail.total_duration_ms / 1000).toFixed(0) }} 秒 · 全程最高评级
          {{ detail.best_rating ? `${detail.best_rating} 星` : "尚未完整通关" }}
        </p>
        <p>最后游玩：{{ date(detail.last_played) }}</p>
        <ol class="level-list">
          <li v-for="l in detail.levels" :key="l.id">
            <span>{{ String(l.id).padStart(2, "0") }} / {{ l.name }}</span
            ><span>{{
              l.completions ? "★".repeat(l.best_rating) : "未完成"
            }}</span
            ><small>参考 {{ l.par }} 次指令 · {{ l.cores }} 核心</small>
          </li>
        </ol>
        <p class="archive-muted">
          设备支持离线探索；这里展示已成功同步的记录。实体游戏本身不依赖云端解锁状态。
        </p>
      </template>
    </section>
    <section class="archive-panel">
      <span class="eyebrow">RECENT EXPEDITIONS</span>
      <h3>游戏历史</h3>
      <p v-if="!history.length && !sessions.length">还没有已同步的游戏记录。</p>
      <div v-for="r in history" :key="r.event_id" class="record">
        <span>GRAVITY SHIFT · L{{ r.level_id }} · 已完成</span
        ><span
          >{{ r.cores }} 核心 · {{ r.rating }} 星 · {{ r.instructions }} 次指令
          · {{ (r.duration_ms / 1000).toFixed(1) }}s</span
        ><small
          >{{ r.time_source === "received" ? "同步于 " : "完成于 "
          }}{{ date(r.completed_at) }}</small
        >
      </div>
      <div
        v-for="r in sessions.filter((s) => s.game_id === 'LIGHTBOUND')"
        :key="r.session_id"
        class="record"
      >
        <span>LIGHTBOUND · {{ r.result === "WIN" ? "通关" : "中途返回" }}</span
        ><span
          >{{ (r.duration_ms / 1000).toFixed(1) }}s · +{{
            r.affection_earned
          }}</span
        ><small>{{ date(r.completed_at) }}</small>
      </div>
    </section>
    <section class="archive-panel">
      <span class="eyebrow">PHYSICAL COMPANION</span>
      <h3>Wio Terminal</h3>
      <p v-if="!devices.length">
        未绑定设备。生成配对码后，在设备串口输入配对命令。
      </p>
      <button :disabled="busy" @click="pair">生成一次性配对码</button>
      <p v-if="pairCode && expiry > now" class="pair-code">
        <code>{{ pairCode }}</code
        ><small
          >{{
            Math.ceil((expiry - now) / 1000)
          }}
          秒后失效；仅显示本次，请勿公开。</small
        >
      </p>
      <p v-else-if="pairCode">配对码已过期，请重新生成。</p>
      <article v-for="d in devices" :key="d.device_id" class="device-row">
        <strong>{{ d.name }}</strong
        ><span :class="{ lit: online(d) }">{{
          d.revoked_at ? "授权已撤销" : online(d) ? "在线" : "离线"
        }}</span>
        <span>固件 {{ d.firmware_version }}</span
        ><small
          >最后心跳 {{ date(d.last_seen) }}<br />最后同步
          {{ date(d.last_sync) }}</small
        >
        <p>
          最近一次心跳上报：{{ d.pending_events }} 条待同步事件{{
            online(d) ? "" : "（离线数据可能已变化）"
          }}
        </p>
        <button
          v-if="!d.revoked_at"
          :disabled="busy"
          @click="revoke(d.device_id)"
        >
          撤销授权
        </button>
      </article>
      <p class="archive-muted">
        仅在 90 秒内收到真实心跳时显示在线。配对成功本身不会显示在线。
      </p>
    </section>
  </div>
</template>
<style scoped>
.gallery {
  display: grid;
  gap: 20px;
  color: #dbe5f7;
}
.gallery-title {
  display: flex;
  justify-content: space-between;
  align-items: center;
}
.gallery h2,
.gallery h3 {
  margin: 8px 0 14px;
}
.game-shelf {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 18px;
}
.archive-card,
.archive-panel {
  background: #0b1424;
  border: 1px solid #26354a;
  border-radius: 14px;
  overflow: hidden;
}
.archive-card img {
  width: 100%;
  height: auto;
  display: block;
  image-rendering: pixelated;
}
.card-copy,
.archive-panel {
  padding: 22px;
}
.archive-panel {
  overflow: visible;
}
.gallery p {
  line-height: 1.7;
}
.gallery button {
  font: inherit;
  color: #a4f3df;
  border: 1px solid #37566a;
  background: #132338;
  padding: 9px 14px;
  border-radius: 7px;
  cursor: pointer;
  margin: 4px 8px 4px 0;
}
.gallery button:disabled {
  opacity: 0.5;
  cursor: default;
}
.gallery button:focus-visible {
  outline: 2px solid #b49fff;
  outline-offset: 3px;
}
.gallery small,
.archive-muted {
  color: #91a3bb;
  font-size: 12px;
}
.archive-error {
  color: #ffc4d0;
}
.record,
.device-row {
  display: flex;
  gap: 10px;
  flex-wrap: wrap;
  padding: 16px 0;
  border-bottom: 1px solid #26354a;
}
.record small {
  width: 100%;
}
.device-row small,
.device-row p {
  width: 100%;
  margin: 2px 0;
}
.lit,
.pair-code code {
  color: #9ff2d9;
}
.pair-code code {
  font-size: 24px;
  letter-spacing: 3px;
}
.pair-code small {
  display: block;
}
.level-list {
  list-style: none;
  padding: 0;
}
.level-list li {
  display: flex;
  flex-wrap: wrap;
  justify-content: space-between;
  gap: 8px;
  border-top: 1px solid #26354a;
  padding: 14px 0;
}
.level-list small {
  width: 100%;
}
@media (max-width: 600px) {
  .game-shelf {
    grid-template-columns: 1fr;
  }
  .archive-panel,
  .card-copy {
    padding: 16px;
  }
  .gallery h2 {
    font-size: 21px;
  }
}
</style>
