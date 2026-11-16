<script setup>
import { computed, nextTick, onMounted, onUnmounted, ref, watch } from "vue";
import {
  cloud,
  api,
  login,
  logout,
  refreshState,
  uniqueId,
  enqueue,
  flushQueue,
  retryReply,
} from "./client.js";
import { renderCanvas } from "../render/canvas.js";
import { EMOTIONS } from "../core/life.js";
const props = defineProps({ life: Object, mood: String, awake: Boolean });
const emit = defineEmits(["close", "play", "reply"]);
const tab = ref("HOME"),
  password = ref(""),
  error = ref(""),
  busy = ref(false),
  draft = ref("");
const messages = ref([]),
  memories = ref([]),
  memoryDraft = ref(""),
  nameDraft = ref(""),
  detail = ref(null);
const chatLog = ref(null),
  avatar = ref(null),
  failed = ref(null);
const tabs = [
  ["HOME", "陪伴"],
  ["CHAT", "聊天"],
  ["MEMORIES", "记忆"],
  ["GAMES", "游戏"],
  ["SETTINGS", "设置"],
];
const state = computed(() => cloud.state);
const petName = computed(() => state.value?.profile.pet_name || "ECHO");
const progress = computed(() =>
  Math.min(
    100,
    ((state.value?.affection_points || 0) /
      (state.value?.next_level_at || 100)) *
      100,
  ),
);
const date = (value) =>
  value
    ? new Date(
        value.includes("T") ? value : value.replace(" ", "T") + "Z",
      ).toLocaleString("zh-CN")
    : "还没有记录";
const source = (value) =>
  value === "ark"
    ? "云端 AI"
    : value === "fallback"
      ? "临时本地回应 · 可重试"
      : "本地回应";
const memoryLabel = (value) =>
  ({
    user: "你留下的记忆",
    game: "游戏经历",
    growth: "关系成长",
    interaction: "陪伴片刻",
  })[value] || value;
async function action(fn) {
  error.value = "";
  try {
    await fn();
  } catch (e) {
    error.value = e.message;
  }
}
async function signIn() {
  busy.value = true;
  await action(async () => {
    await login(password.value);
    password.value = "";
    await loadTab();
  });
  busy.value = false;
}
async function signOut() {
  await action(async () => {
    await logout();
    messages.value = [];
    memories.value = [];
  });
}
async function loadTab() {
  if (!cloud.authenticated) return;
  if (tab.value === "CHAT")
    messages.value = (await api("/conversations")).items;
  if (tab.value === "MEMORIES") memories.value = (await api("/memories")).items;
  if (tab.value === "SETTINGS") nameDraft.value = petName.value;
}
watch(tab, () => action(loadTab));
watch(
  () => cloud.authenticated,
  (value) => {
    if (value) void action(loadTab);
  },
);
watch(messages, async () => {
  await nextTick();
  if (chatLog.value) chatLog.value.scrollTop = chatLog.value.scrollHeight;
});
async function send(message = draft.value, requestId = uniqueId()) {
  if (!message.trim() || busy.value) return;
  busy.value = true;
  error.value = "";
  failed.value = null;
  const input = message.trim();
  draft.value = "";
  messages.value = [
    ...messages.value,
    {
      role: "user",
      content: input,
      request_id: requestId,
      id: "pending-" + requestId,
    },
  ];
  try {
    const reply = await api("/chat", {
      method: "POST",
      body: { message: input, request_id: requestId },
    });
    messages.value = (await api("/conversations")).items;
    emit("reply", reply);
    await refreshState();
  } catch (e) {
    error.value = e.message;
    failed.value = { message: input, requestId };
  } finally {
    busy.value = false;
  }
}
function retryChat(row) {
  const user = messages.value.find(
    (item) => item.request_id === row.request_id && item.role === "user",
  );
  if (user) void send(user.content, row.request_id);
}
async function accompany() {
  await action(async () => {
    await enqueue({
      event_id: uniqueId(),
      event_type: "companion_interaction",
    });
  });
}
async function saveMemory() {
  await action(async () => {
    await api("/memories", {
      method: "POST",
      body: { content: memoryDraft.value },
    });
    memoryDraft.value = "";
    await loadTab();
  });
}
async function removeMemory(id) {
  await action(async () => {
    await api("/memories/" + id, { method: "DELETE" });
    await loadTab();
  });
}
async function recap() {
  tab.value = "CHAT";
  await action(loadTab);
  await send("我们上次玩了什么？");
}
let raf;
onMounted(() => {
  const draw = (time) => {
    if (avatar.value)
      renderCanvas(
        avatar.value.getContext("2d"),
        { screen: "life", life: props.life },
        time / 1000,
      );
    raf = requestAnimationFrame(draw);
  };
  raf = requestAnimationFrame(draw);
  void action(loadTab);
});
onUnmounted(() => cancelAnimationFrame(raf));
</script>

<template>
  <section class="cloud-console" aria-label="ECHO 云端控制台">
    <div class="console-heading">
      <div>
        <span class="eyebrow">CLOUD BRAIN / 0.2.0</span>
        <h1>{{ petName }} 的小小世界</h1>
        <p>让一起走过的路，慢慢成为回忆。</p>
      </div>
      <button class="secondary-button" @click="emit('close')">
        返回终端 ↗
      </button>
    </div>
    <div class="cloud-status">
      <span :class="{ connected: cloud.online }">{{
        cloud.online ? "● 服务器已连接" : "○ LOCAL / OFFLINE"
      }}</span
      ><span>{{ cloud.pending }} 条经历待同步</span
      ><span v-if="cloud.syncing">正在同步…</span>
    </div>
    <p v-if="cloud.storageError" class="console-error" role="alert">
      {{ cloud.storageError }}
    </p>
    <div v-if="!cloud.authenticated" class="cloud-login">
      <div class="login-signal">✦</div>
      <h2>连接你的 ECHO</h2>
      <p>终端和游戏随时可以玩。登录后，经历会保存在你的云端记忆里。</p>
      <p v-if="cloud.needsSetup" class="console-error">
        请先在项目 .env 中配置 APP_PASSWORD 与 FLASK_SECRET_KEY，再重启后端。API
        Key 也仅在后端 .env 配置。
      </p>
      <form @submit.prevent="signIn">
        <label for="echo-password">单用户访问密码</label
        ><input
          id="echo-password"
          v-model="password"
          type="password"
          autocomplete="current-password"
          required
          minlength="12"
          placeholder="填写 .env 中的 APP_PASSWORD"
        /><button class="primary-button" :disabled="busy || cloud.needsSetup">
          {{ busy ? "连接中…" : "登录云端控制台" }}
        </button>
      </form>
      <button class="text-button" @click="emit('close')">
        先回终端陪伴 ECHO
      </button>
    </div>
    <template v-else>
      <div v-if="tab === 'HOME'" class="console-home">
        <div class="avatar-card">
          <canvas
            ref="avatar"
            width="320"
            height="240"
            :aria-label="`${petName} 当前表情：${EMOTIONS[mood].label}`"
          ></canvas
          ><span>{{ petName }} · {{ EMOTIONS[mood].label }}</span>
        </div>
        <div class="relationship-card">
          <span class="eyebrow">OUR CONNECTION</span>
          <h2>
            {{ state?.relationship_level || "初识" }}
            <small>{{ state?.affection_points ?? "—" }} 点好感度</small>
          </h2>
          <div class="relationship-meter">
            <i :style="{ width: progress + '%' }"></i>
          </div>
          <p>
            {{
              state?.next_level_at
                ? `距离下一等级还需要 ${state.points_to_next} 点`
                : "已到达挚友等级"
            }}
          </p>
          <div class="console-actions">
            <button class="primary-button" @click="accompany">
              陪你待一会儿 +</button
            ><button class="secondary-button" :disabled="busy" @click="recap">
              一起回顾
            </button>
          </div>
          <p class="console-fine">
            主动陪伴每天最多计分三次；普通聊天不直接加分。
          </p>
        </div>
        <div class="console-card">
          <span class="eyebrow">LAST INTERACTION</span>
          <h3>
            {{
              state?.latest_interaction
                ? state.latest_interaction.event_type === "game_completed"
                  ? "一起探索了迷宫"
                  : state.latest_interaction.event_type === "chat"
                    ? "刚才聊了一会儿"
                    : "你来陪伴了我"
                : "我们刚刚相遇"
            }}
          </h3>
          <p>{{ date(state?.latest_interaction?.received_at) }}</p>
          <p v-if="cloud.lastReply" class="latest-quote">
            “{{ cloud.lastReply.reply }}”
            <small>{{ source(cloud.lastReply.source) }}</small>
          </p>
        </div>
        <div class="console-card">
          <span class="eyebrow">LAST ADVENTURE</span
          ><template v-if="state?.games.length"
            ><h3>
              LIGHTBOUND ·
              {{ state.games[0].result === "WIN" ? "找到光了" : "探索未完成" }}
            </h3>
            <p>
              {{ (state.games[0].duration_ms / 1000).toFixed(1) }} 秒 ·
              {{ JSON.parse(state.games[0].actions_json).movement_count }} 步
            </p>
            <p>{{ date(state.games[0].completed_at) }}</p></template
          >
          <p v-else>还没有保存的游戏经历，去探索第一束光吧。</p>
          <button class="text-button" :disabled="!awake" @click="emit('play')">
            进入 LIGHTBOUND ↗
          </button>
        </div>
      </div>
      <section v-if="tab === 'CHAT'" class="console-card chat-card">
        <div class="chat-heading">
          <div>
            <h2>和 {{ petName }} 聊一会儿</h2>
            <p>
              {{
                state?.ai_configured
                  ? "回复由云端模型生成，情绪会同步到终端。"
                  : "AI 尚未配置；当前只会显示明确标注的临时本地回应。"
              }}
            </p>
          </div>
          <span>{{ EMOTIONS[mood].label }}</span>
        </div>
        <div ref="chatLog" class="chat-log" aria-live="polite">
          <p v-if="!messages.length" class="empty-state">
            你想让我认识怎样的世界？
          </p>
          <article
            v-for="row in messages"
            :key="row.id"
            class="message"
            :class="row.role"
          >
            <span>{{ row.role === "user" ? "你" : petName }}</span>
            <p>{{ row.content }}</p>
            <small v-if="row.role === 'assistant'"
              >{{ source(row.source) }} · {{ row.emotion }}</small
            ><button
              v-if="row.role === 'assistant' && row.source === 'fallback'"
              class="text-button"
              :disabled="busy"
              @click="retryChat(row)"
            >
              重试云端回复
            </button>
          </article>
          <p v-if="busy" class="chat-loading">{{ petName }} 正在整理想法…</p>
        </div>
        <form class="chat-compose" @submit.prevent="send()">
          <textarea
            v-model="draft"
            maxlength="1000"
            rows="2"
            placeholder="给 ECHO 留一句话…"
            aria-label="聊天消息"
            required
          ></textarea
          ><button class="primary-button" :disabled="busy || !draft.trim()">
            发送 ↗
          </button>
        </form>
        <button
          v-if="failed"
          class="text-button"
          :disabled="busy"
          @click="send(failed.message, failed.requestId)"
        >
          重新发送刚才的消息
        </button>
      </section>
      <section v-if="tab === 'MEMORIES'" class="console-card">
        <div class="section-intro">
          <span class="eyebrow">THINGS WE KEEP</span>
          <h2>记忆，不只是一段记录。</h2>
          <p>游戏、成长和陪伴会自动留下。你也可以亲手存下一句话。</p>
        </div>
        <form class="memory-compose" @submit.prevent="saveMemory">
          <textarea
            v-model="memoryDraft"
            required
            maxlength="500"
            rows="2"
            aria-label="新记忆"
            placeholder="想让 ECHO 记住什么？"
          ></textarea
          ><button class="primary-button">保存记忆 +</button>
        </form>
        <p v-if="!memories.length" class="empty-state">
          这里还很安静。一起创造第一段回忆吧。
        </p>
        <details
          v-for="memory in memories"
          :key="memory.id"
          class="memory-item"
        >
          <summary>
            <span>{{ memoryLabel(memory.memory_type) }}</span
            ><time>{{ date(memory.created_at) }}</time>
            <p>{{ memory.content }}</p>
          </summary>
          <div class="memory-detail">
            <p>{{ memory.content }}</p>
            <small
              >重要程度 {{ memory.importance }} ·
              {{
                memory.memory_type === "user"
                  ? "你主动保存的记忆"
                  : "来自真实事件的自动记录"
              }}</small
            ><button
              v-if="memory.memory_type === 'user'"
              class="text-button"
              @click="removeMemory(memory.id)"
            >
              删除这条记忆
            </button>
          </div>
        </details>
      </section>
      <section v-if="tab === 'GAMES'" class="console-games">
        <div class="console-card game-entry">
          <span class="eyebrow">AVAILABLE / 001</span>
          <h2>LIGHTBOUND</h2>
          <h3>光影迷宫</h3>
          <p>倾斜终端，遮住光。在暗处找到回来的路。</p>
          <button
            class="primary-button"
            :disabled="!awake"
            @click="emit('play')"
          >
            {{ awake ? "开始探索 ↗" : "终端正在唤醒…" }}
          </button>
        </div>
        <div class="console-card game-entry future-game">
          <span class="eyebrow">COMING NEXT / 002</span>
          <h2>GRAVITY SHIFT</h2>
          <h3>重力迷航</h3>
          <p>
            {{
              (state?.affection_points || 0) >= 20
                ? "已解锁，内容即将开放。"
                : `还需要 ${20 - (state?.affection_points || 0)} 点好感度解锁。`
            }}
          </p>
          <div class="relationship-meter">
            <i
              :style="{
                width:
                  Math.min(100, ((state?.affection_points || 0) / 20) * 100) +
                  '%',
              }"
            ></i>
          </div>
          <p class="console-fine">本版本仅展示解锁进度，尚无可玩内容。</p>
        </div>
        <div class="console-card game-history">
          <h3>一起走过的路</h3>
          <p v-if="!state?.games.length">还没有已同步的游戏。</p>
          <div
            v-for="game in state?.games"
            :key="game.session_id"
            class="history-row"
          >
            <span
              >LIGHTBOUND ·
              {{ game.result === "WIN" ? "通关" : "中途返回" }}</span
            ><span
              >{{ (game.duration_ms / 1000).toFixed(1) }}s · +{{
                game.affection_earned
              }}</span
            ><small>{{ date(game.completed_at) }}</small>
          </div>
        </div>
      </section>
      <section v-if="tab === 'SETTINGS'" class="console-card settings-card">
        <span class="eyebrow">A LITTLE PERSONAL SPACE</span>
        <h2>照顾你的小小伙伴</h2>
        <form
          @submit.prevent="
            action(async () => {
              await api('/profile', {
                method: 'PATCH',
                body: { pet_name: nameDraft },
              });
              await refreshState();
            })
          "
        >
          <label for="pet-name">ECHO 的名字</label>
          <div class="name-form">
            <input
              id="pet-name"
              v-model="nameDraft"
              maxlength="24"
              required
            /><button class="secondary-button">保存名字</button>
          </div>
        </form>
        <dl>
          <div>
            <dt>当前模型</dt>
            <dd>{{ state?.model }}</dd>
          </div>
          <div>
            <dt>AI 服务</dt>
            <dd>
              {{
                state?.ai_configured
                  ? "已配置（密钥仅在后端）"
                  : "未配置 · 本地临时回应"
              }}
            </dd>
          </div>
          <div>
            <dt>API 请求 / 成功</dt>
            <dd>
              {{ state?.usage.requests }} /
              {{ state?.usage.successful_requests }}
            </dd>
          </div>
          <div>
            <dt>输入 / 输出 Token</dt>
            <dd>
              {{ state?.usage.prompt_tokens }} /
              {{ state?.usage.completion_tokens }}
            </dd>
          </div>
          <div>
            <dt>累计 Token</dt>
            <dd>{{ state?.usage.total_tokens }}</dd>
          </div>
          <div>
            <dt>同步状态</dt>
            <dd>
              {{ cloud.online ? "服务器可达" : "离线" }} ·
              {{ cloud.pending }} 条待同步
              <button
                class="text-button"
                :disabled="cloud.syncing"
                @click="action(() => flushQueue(true))"
              >
                立即同步
              </button>
            </dd>
          </div>
          <div>
            <dt>系统版本</dt>
            <dd>v0.2.0 Cloud Brain</dd>
          </div>
        </dl>
        <div v-if="state?.pending_replies.length" class="pending-replies">
          <h3>已保存经历，等待云端补充回应</h3>
          <div v-for="event in state.pending_replies" :key="event.event_id">
            <code>{{ event.event_id.slice(0, 12) }}…</code
            ><button
              v-if="event.ai_attempts < 3"
              class="text-button"
              @click="action(() => retryReply(event.event_id))"
            >
              重试生成</button
            ><small v-else>本事件已达三次请求上限</small>
          </div>
        </div>
        <p class="console-fine">
          Token 统计来自模型接口返回的 usage。未配置 AI
          时不产生模型请求。公网部署需 HTTPS 与生产配置。
        </p>
        <button class="secondary-button" @click="signOut">退出登录</button>
      </section>
    </template>
    <p v-if="error" class="console-error" role="alert">{{ error }}</p>
    <p v-if="cloud.error && cloud.pending" class="console-error">
      {{ cloud.error }}
    </p>
    <nav class="console-nav" aria-label="云端控制台导航">
      <button
        v-for="[id, label] in tabs"
        :key="id"
        :class="{ active: tab === id }"
        @click="tab = id"
      >
        <span>{{ id }}</span
        ><small>{{ label }}</small>
      </button>
    </nav>
  </section>
</template>

<style scoped>
.cloud-console {
  max-width: 1050px;
  margin: 36px auto 0;
  padding-bottom: 100px;
}
.console-heading {
  display: flex;
  justify-content: space-between;
  align-items: center;
  gap: 20px;
}
.console-heading h1 {
  font-size: 28px;
  font-weight: 500;
  letter-spacing: 1px;
  margin: 15px 0 10px;
}
.console-heading p,
.cloud-console p {
  font-size: 12px;
  line-height: 1.9;
  color: #8c9ab3;
}
.cloud-status {
  display: flex;
  gap: 18px;
  flex-wrap: wrap;
  margin: 22px 0;
  color: #7e8a9f;
  font: 10px var(--mono);
}
.cloud-status .connected {
  color: #8bd6c1;
}
.cloud-console h2 {
  font-size: 22px;
  font-weight: 500;
}
.cloud-console h3 {
  font-size: 15px;
  font-weight: 500;
}
.console-card,
.relationship-card,
.avatar-card,
.cloud-login {
  border: 1px solid #2a2e43;
  background: linear-gradient(130deg, #161a28, #10131e);
  border-radius: 12px;
  padding: 25px;
}
.console-home {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 20px;
}
.avatar-card {
  padding: 10px;
  overflow: hidden;
}
.avatar-card canvas {
  display: block;
  width: 100%;
  height: auto;
  aspect-ratio: 4/3;
  image-rendering: pixelated;
  border-radius: 7px;
}
.avatar-card > span {
  display: block;
  text-align: center;
  font-size: 11px;
  color: #8da2bd;
  margin: 12px;
}
.relationship-card {
  display: flex;
  flex-direction: column;
  justify-content: center;
}
.relationship-card h2 {
  margin: 18px 0;
}
.relationship-card small {
  font-size: 12px;
  color: #b4a1dc;
  margin-left: 12px;
}
.relationship-meter {
  background: #282c40;
  border-radius: 5px;
  height: 5px;
  overflow: hidden;
}
.relationship-meter i {
  display: block;
  height: 100%;
  background: linear-gradient(90deg, #8872c5, #91ded4);
  transition: width 0.8s;
}
.console-actions {
  display: flex;
  gap: 10px;
  flex-wrap: wrap;
  margin: 10px 0;
}
.cloud-console .console-fine {
  font-size: 10px;
  color: #697891;
}
.latest-quote small {
  display: block;
  color: #687993;
  font-size: 9px;
}
.console-nav {
  position: fixed;
  z-index: 25;
  bottom: 15px;
  left: 50%;
  transform: translateX(-50%);
  width: min(570px, calc(100% - 32px));
  display: grid;
  grid-template-columns: repeat(5, 1fr);
  padding: 8px;
  background: #111622f5;
  border: 1px solid #39344d;
  border-radius: 14px;
  box-shadow: 0 -10px 35px #0005;
  backdrop-filter: blur(12px);
}
.console-nav button {
  background: none;
  color: #69768f;
  border-radius: 8px;
  padding: 9px 2px;
}
.console-nav button.active {
  background: #2d2541;
  color: #d6c2f8;
}
.console-nav span {
  font: 9px var(--mono);
  letter-spacing: 0.6px;
}
.console-nav small {
  display: block;
  font-size: 10px;
  margin-top: 7px;
}
.cloud-login {
  text-align: center;
  max-width: 530px;
  margin: 35px auto;
}
.login-signal {
  font-size: 42px;
  color: #a994df;
  margin: 10px;
}
.cloud-login form {
  display: flex;
  flex-direction: column;
  text-align: left;
  gap: 12px;
  margin: 30px 0 15px;
}
.cloud-console label {
  font-size: 11px;
  color: #96a5c0;
}
.cloud-console input,
.cloud-console textarea {
  font:
    12px "Segoe UI",
    "Microsoft YaHei",
    sans-serif;
  background: #0b101b;
  border: 1px solid #343b51;
  border-radius: 7px;
  color: #d3e1f5;
  padding: 13px;
  min-width: 0;
  outline: none;
  resize: vertical;
}
.cloud-console input:focus,
.cloud-console textarea:focus {
  border-color: #a991da;
}
.console-error {
  background: #382233;
  border: 1px solid #795067;
  border-radius: 7px;
  padding: 12px 15px;
  color: #f0b9c7 !important;
  font-size: 11px !important;
  overflow-wrap: anywhere;
}
.chat-heading {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 15px;
}
.chat-heading h2 {
  margin: 0 0 9px;
}
.chat-heading p {
  margin: 0;
}
.chat-heading > span {
  font-size: 11px;
  color: #a9dfcd;
  border: 1px solid #374e48;
  border-radius: 15px;
  padding: 5px 10px;
  white-space: nowrap;
}
.chat-log {
  height: 420px;
  overflow-y: auto;
  margin: 25px 0;
  padding: 5px 8px;
  display: flex;
  flex-direction: column;
  gap: 17px;
  scrollbar-color: #4c4164 transparent;
}
.message {
  max-width: 82%;
  align-self: flex-start;
  background: #1c2332;
  border: 1px solid #323d53;
  border-radius: 13px 13px 13px 3px;
  padding: 13px 16px;
}
.message.user {
  align-self: flex-end;
  background: #30253f;
  border-color: #534064;
  border-radius: 13px 13px 3px 13px;
}
.message > span {
  font-size: 9px;
  color: #a39ac3;
}
.message p {
  margin: 8px 0 !important;
  color: #d0daeb !important;
  white-space: pre-wrap;
  overflow-wrap: anywhere;
  font-size: 13px !important;
}
.message small {
  font-size: 8px;
  color: #8995ac;
}
.chat-compose,
.memory-compose {
  display: flex;
  gap: 12px;
  align-items: center;
}
.chat-compose textarea,
.memory-compose textarea {
  flex: 1;
}
.chat-compose .primary-button,
.memory-compose .primary-button {
  min-width: 0;
  white-space: nowrap;
  justify-content: center;
}
.chat-loading {
  color: #af9ad7 !important;
  font-size: 11px !important;
}
.empty-state {
  text-align: center;
  margin: 50px auto !important;
  color: #677990 !important;
}
.section-intro h2 {
  margin: 18px 0 10px;
}
.memory-compose {
  margin: 25px 0;
}
.memory-item {
  border-top: 1px solid #2b3144;
  padding: 18px 0;
}
.memory-item summary {
  cursor: pointer;
  list-style: none;
}
.memory-item summary > span {
  font-size: 10px;
  color: #b7a0e0;
}
.memory-item time {
  float: right;
  font-size: 9px;
  color: #64758f;
}
.memory-item summary p {
  margin: 10px 0 0;
  color: #bbc8de;
}
.memory-detail {
  border-left: 2px solid #665080;
  padding: 1px 16px;
  margin-top: 15px;
}
.memory-detail small {
  font-size: 10px;
  color: #72829a;
}
.console-games {
  display: grid;
  grid-template-columns: 1fr 1fr;
  gap: 20px;
}
.game-entry {
  padding: 30px;
}
.game-entry h2 {
  letter-spacing: 2px;
  color: #d6c2f6;
  margin-top: 28px;
}
.game-entry h3 {
  color: #9b95b7;
}
.game-entry .primary-button {
  margin-top: 25px;
  width: fit-content;
}
.future-game {
  background: linear-gradient(120deg, #151b2b, #10151f);
}
.future-game h2 {
  color: #91abbf;
}
.game-history {
  grid-column: 1/-1;
}
.history-row {
  border-top: 1px solid #293145;
  padding: 15px 0;
  display: flex;
  gap: 20px;
  justify-content: space-between;
  font-size: 11px;
  color: #99aac5;
  flex-wrap: wrap;
}
.history-row small {
  color: #5f728e;
}
.settings-card {
  max-width: 760px;
  margin: auto;
}
.settings-card h2 {
  margin: 20px 0 30px;
}
.name-form {
  display: flex;
  gap: 12px;
  margin: 10px 0 30px;
}
.name-form input {
  flex: 1;
}
.name-form button {
  white-space: nowrap;
  min-width: 0;
}
.settings-card dl > div {
  display: flex;
  justify-content: space-between;
  gap: 24px;
  border-top: 1px solid #2b3143;
  padding: 16px 0;
  font-size: 11px;
}
.settings-card dt {
  color: #73849e;
  flex-shrink: 0;
}
.settings-card dd {
  margin: 0;
  color: #bcc8dd;
  text-align: right;
  overflow-wrap: anywhere;
  min-width: 0;
}
.pending-replies {
  border: 1px solid #353347;
  border-radius: 7px;
  padding: 14px;
  margin: 20px 0;
}
.pending-replies h3 {
  font-size: 12px;
}
.pending-replies > div {
  display: flex;
  align-items: center;
  justify-content: space-between;
  font-size: 10px;
}
.pending-replies code {
  color: #7b8ca6;
}
.console-error + p {
  margin-top: 10px;
}
@media (max-width: 650px) {
  .cloud-console {
    margin-top: 25px;
  }
  .console-heading h1 {
    font-size: 22px;
  }
  .console-heading p {
    font-size: 10px;
  }
  .console-heading .secondary-button {
    font-size: 9px;
    flex: none;
    padding: 10px;
    min-width: 0;
  }
  .console-home,
  .console-games {
    grid-template-columns: 1fr;
  }
  .console-card,
  .relationship-card {
    padding: 20px;
  }
  .console-home .avatar-card {
    max-width: 390px;
    width: 100%;
    margin: auto;
  }
  .chat-log {
    height: 45vh;
    min-height: 240px;
    padding: 0;
  }
  .chat-heading h2 {
    font-size: 18px;
  }
  .message {
    max-width: 94%;
    padding: 11px 13px;
  }
  .message p {
    font-size: 12px !important;
  }
  .cloud-console h2 {
    font-size: 20px;
  }
  .chat-compose,
  .memory-compose {
    align-items: stretch;
    gap: 8px;
  }
  .chat-compose .primary-button,
  .memory-compose .primary-button {
    padding: 10px;
    font-size: 10px;
  }
  .cloud-console textarea {
    font-size: 12px;
    padding: 11px;
  }
  .settings-card dl > div {
    font-size: 10px;
    gap: 10px;
  }
  .name-form {
    gap: 8px;
  }
  .name-form button {
    font-size: 10px;
    padding: 10px;
  }
  .memory-item time {
    font-size: 8px;
  }
  .cloud-login {
    padding: 22px 18px;
  }
  .console-nav {
    bottom: calc(8px + env(safe-area-inset-bottom));
  }
  .console-status {
    font-size: 8px;
  }
}
</style>
