<script setup>
import { computed, onMounted, onUnmounted, ref } from "vue";
import { VirtualSensors, DIRECTIONS } from "./core/sensors.js";
import { DigitalLife, EMOTIONS } from "./core/life.js";
import { LightboundGame, formatTime, gameResponse } from "./core/game.js";
import { renderCanvas } from "./render/canvas.js";
import {
  cloud,
  initCloud,
  stopCloud,
  uniqueId,
  queueGame,
} from "./cloud/client.js";
import CloudConsole from "./cloud/CloudConsole.vue";

const sensors = new VirtualSensors(),
  life = new DigitalLife(),
  game = new LightboundGame();
const canvas = ref(null),
  screen = ref("life"),
  debug = ref(false),
  menuIndex = ref(0);
const lastRun = ref(null),
  statsReturn = ref("life"),
  frame = ref(0);
const speechSource = ref("preset");
const consoleOpen = ref(
  location.pathname.startsWith("/console") || location.hash === "#console",
);
function openConsole() {
  if (screen.value === "playing") pause();
  sensors.releaseAll();
  consoleOpen.value = true;
}
function closeConsole() {
  consoleOpen.value = false;
  if (location.pathname.startsWith("/console"))
    history.replaceState(null, "", "/");
}
function playFromConsole() {
  if (!life.awake) return;
  closeConsole();
  if (screen.value === "paused") {
    returnLife();
  }
  enterGame();
}
function chatReply(result) {
  life.interact();
  life.say(result.reply, 16);
  life.setEmotion(result.emotion, 12);
  speechSource.value = result.source;
}
let runEventId = null,
  runQueued = false,
  runFeedback = null;
function finishRun(run) {
  if (!runEventId || runQueued) return;
  runQueued = true;
  queueGame(runEventId, run).catch((error) => {
    cloud.error = error.message;
    runQueued = false;
  });
}
function applyCloudReply(result) {
  if (result.event_id === runEventId) runFeedback = result;
  if (
    screen.value === "life" &&
    life.awake &&
    (result.event_id === runEventId || result.level_changes?.length)
  ) {
    life.say(result.reply, 16);
    life.setEmotion(result.emotion, 12);
    speechSource.value = result.source;
  }
}
const ui = computed(() => {
  frame.value;
  return {
    awake: life.awake,
    mood: life.emotion,
    label: EMOTIONS[life.emotion].label,
    color: EMOTIONS[life.emotion].color,
    sleeping: life.sleeping,
    light: Math.round(sensors.light),
    dark: sensors.dark,
    x: sensors.accel.x.toFixed(2),
    y: sensors.accel.y.toFixed(2),
    z: sensors.accel.z.toFixed(2),
    joystick: sensors.joystick,
    buttons: [...sensors.buttons].join(" + ") || "—",
    player: `${game.player.x}, ${game.player.y}`,
    timer: formatTime(game.elapsed),
    moves: game.moves,
    speech: life.text,
    mode: ["life", "menu"].includes(screen.value) ? "LIFE" : "GAME",
    cover: sensors.covers.size > 0,
    tilt: sensors.directionKey,
  };
});
const primaryLabel = computed(
  () =>
    ({
      life: ui.value.awake ? "连接 ECHO" : "正在唤醒…",
      menu: "确认选择",
      title: "查看操作",
      tutorial: "开始探索",
      playing: "暂停探索",
      paused: "继续探索",
      won: "返回桌宠",
      stats: "返回",
    })[screen.value],
);
const statusLabel = computed(
  () =>
    ({
      life: ui.value.sleeping
        ? "正在休息"
        : ui.value.awake
          ? "陪伴中"
          : "首次接触",
      menu: "选择目的地",
      title: "新的冒险",
      tutorial: "准备探索",
      playing: "探索中",
      paused: "已暂停",
      won: "探索完成",
      stats: "本局成绩",
    })[screen.value],
);

function interact() {
  life.interact();
}
function changeMood(key) {
  if (!life.awake) return;
  interact();
  life.setEmotion(key);
  life.say(EMOTIONS[key].line);
  speechSource.value = "preset";
}
function enterGame() {
  if (!life.awake || !["life", "menu"].includes(screen.value)) return;
  interact();
  life.setEmotion("CURIOUS");
  screen.value = "title";
  revealScreen();
}
function revealScreen() {
  if (window.matchMedia("(max-width: 850px)").matches)
    requestAnimationFrame(() =>
      canvas.value?.scrollIntoView({ block: "center", behavior: "smooth" }),
    );
}
function startGame() {
  interact();
  if (runEventId && !runQueued && ["playing", "paused"].includes(screen.value))
    finishRun(game.snapshot("abandoned"));
  game.start();
  runEventId = uniqueId();
  runQueued = false;
  runFeedback = null;
  screen.value = "playing";
  revealScreen();
}
function returnLife() {
  if (["playing", "paused", "won"].includes(screen.value)) {
    lastRun.value = game.snapshot(game.status === "won" ? "won" : "abandoned");
    finishRun(lastRun.value);
    game.status = game.status === "won" ? "won" : "abandoned";
    life.say(gameResponse(lastRun.value), 16);
    life.setEmotion(lastRun.value.completed ? "HAPPY" : "CALM", 12);
    speechSource.value = "preset";
  }
  life.interact();
  sensors.releaseAll();
  screen.value = "life";
  if (runFeedback) applyCloudReply(runFeedback);
}
function confirm() {
  interact();
  if (screen.value === "life" && life.awake) {
    screen.value = "menu";
    menuIndex.value = 0;
  } else if (screen.value === "menu") {
    if (menuIndex.value === 0) enterGame();
    else if (menuIndex.value === 1) {
      changeMood("HAPPY");
      screen.value = "life";
    } else screen.value = "life";
  } else if (screen.value === "title") screen.value = "tutorial";
  else if (screen.value === "tutorial") startGame();
  else if (screen.value === "playing") pause();
  else if (screen.value === "paused") resume();
  else if (screen.value === "won") returnLife();
  else if (screen.value === "stats") screen.value = statsReturn.value;
}
function pause() {
  game.status = "paused";
  screen.value = "paused";
  sensors.releaseAll();
}
function resume() {
  game.status = "playing";
  screen.value = "playing";
}
function back() {
  interact();
  if (screen.value === "playing") pause();
  else if (screen.value === "stats") screen.value = statsReturn.value;
  else returnLife();
}
function showStats() {
  if (!lastRun.value && screen.value !== "won") return;
  statsReturn.value = screen.value;
  screen.value = "stats";
}
function direction(source, key, pressed) {
  sensors.direction(source, key, pressed);
  if (pressed) {
    interact();
    if (screen.value === "menu")
      menuIndex.value =
        (menuIndex.value + (key === "ArrowUp" || key === "ArrowLeft" ? 2 : 1)) %
        3;
  }
}
function cover(source, pressed) {
  sensors.cover(source, pressed);
  if (pressed) interact();
}
function hardwareButton(name, action) {
  sensors.button(name, true);
  action();
  window.setTimeout(() => sensors.button(name, false), 140);
}
function touchDirection(event, key) {
  event.preventDefault();
  event.currentTarget.setPointerCapture(event.pointerId);
  direction(`pointer:${event.pointerId}`, key, true);
}
function releasePointer(event) {
  sensors.direction(`pointer:${event.pointerId}`, "", false);
  sensors.cover(`pointer:${event.pointerId}`, false);
}
function touchCover(event) {
  event.preventDefault();
  event.currentTarget.setPointerCapture(event.pointerId);
  cover(`pointer:${event.pointerId}`, true);
}
const handledKeys = new Set([
  ...Object.keys(DIRECTIONS),
  "Space",
  "Enter",
  "Escape",
  "KeyR",
  "KeyD",
]);
function keyDown(event) {
  if (consoleOpen.value) {
    if (event.code === "Escape") closeConsole();
    return;
  }
  if (
    event.ctrlKey ||
    event.metaKey ||
    event.altKey ||
    !handledKeys.has(event.code) ||
    /INPUT|TEXTAREA|SELECT/.test(event.target.tagName)
  )
    return;
  event.preventDefault();
  if (event.repeat) return;
  if (DIRECTIONS[event.code]) direction(event.code, event.code, true);
  else if (event.code === "Space") cover("keyboard", true);
  else if (event.code === "Enter") {
    sensors.button("CONFIRM", true);
    confirm();
  } else if (event.code === "Escape") {
    sensors.button("BACK", true);
    back();
  } else if (
    event.code === "KeyR" &&
    ["playing", "paused", "won", "tutorial"].includes(screen.value)
  )
    startGame();
  else if (event.code === "KeyD") debug.value = !debug.value;
}
function keyUp(event) {
  if (DIRECTIONS[event.code]) sensors.direction(event.code, "", false);
  else if (event.code === "Space") sensors.cover("keyboard", false);
  else if (event.code === "Enter") sensors.button("CONFIRM", false);
  else if (event.code === "Escape") sensors.button("BACK", false);
}
function loseFocus() {
  sensors.releaseAll();
  if (screen.value === "playing") pause();
}
function visibility() {
  if (document.hidden) loseFocus();
}
let raf,
  prev = 0,
  uiElapsed = 0;
onMounted(() => {
  void initCloud(applyCloudReply);
  const ctx = canvas.value.getContext("2d");
  const tick = (now) => {
    const dt = prev ? Math.min((now - prev) / 1000, 0.05) : 0;
    prev = now;
    sensors.update(dt);
    life.update(dt, sensors, ui.value.mode === "LIFE");
    if (screen.value === "playing") {
      game.update(dt, sensors);
      const { x, y } = sensors.vector;
      if (x || y) game.move(x, y, sensors.dark);
      if (game.status === "won") {
        lastRun.value = game.snapshot("won");
        finishRun(lastRun.value);
        screen.value = "won";
        sensors.releaseAll();
      }
    }
    renderCanvas(
      ctx,
      {
        screen: screen.value,
        life,
        game,
        sensors,
        menuIndex: menuIndex.value,
        lastRun: lastRun.value,
      },
      now / 1000,
    );
    uiElapsed += dt;
    if (uiElapsed > 0.08) {
      frame.value++;
      uiElapsed = 0;
    }
    raf = requestAnimationFrame(tick);
  };
  raf = requestAnimationFrame(tick);
  window.addEventListener("keydown", keyDown);
  window.addEventListener("keyup", keyUp);
  window.addEventListener("blur", loseFocus);
  document.addEventListener("visibilitychange", visibility);
});
onUnmounted(() => {
  stopCloud();
  cancelAnimationFrame(raf);
  sensors.releaseAll();
  window.removeEventListener("keydown", keyDown);
  window.removeEventListener("keyup", keyUp);
  window.removeEventListener("blur", loseFocus);
  document.removeEventListener("visibilitychange", visibility);
});
</script>

<template>
  <div class="app-shell">
    <header class="topbar">
      <a class="wordmark" href="#" aria-label="ECHO 首页" @click.prevent="back"
        ><span class="brand-glyph">e</span>ECHO<span class="version"
          >v0.2.0</span
        ></a
      >
      <button class="header-center cloud-entry" @click="openConsole">
        云端控制台 ↗
      </button>
      <div class="local-indicator">
        <i></i>
        {{
          cloud.online
            ? cloud.authenticated
              ? "CLOUD CONNECTED"
              : "LOCAL / LOGIN REQUIRED"
            : "LOCAL / OFFLINE"
        }}
        <span v-if="cloud.pending"> · {{ cloud.pending }} 待同步</span>
      </div>
    </header>

    <div v-if="cloud.growth" class="growth-toast" role="status">
      <span>✦</span> 我们更靠近了一点 · {{ cloud.growth.level }}
    </div>
    <CloudConsole
      v-if="consoleOpen"
      :life="life"
      :mood="ui.mood"
      :awake="ui.awake"
      @close="closeConsole"
      @play="playFromConsole"
      @reply="chatReply"
    />
    <main v-show="!consoleOpen">
      <section class="intro">
        <div>
          <div class="eyebrow"><span></span> PROJECT ECHO / FIRST CONTACT</div>
          <h1>一束光，<span>一个小小的生命。</span></h1>
          <p>倾斜、靠近、一起探索。它的世界，因你而亮起。</p>
        </div>
        <div class="experiment-tag">
          <span>EXPERIMENT</span><strong>001<span> / ∞</span></strong>
        </div>
      </section>

      <div class="workspace">
        <section class="simulator-column" aria-label="ECHO 虚拟终端">
          <div class="device-topline">
            <span
              ><i class="status-dot"></i> {{ ui.mode }} MODE
              <span class="muted">/ {{ statusLabel }}</span></span
            ><span>WIO TERMINAL EMULATOR</span>
          </div>
          <div class="device" :class="{ 'game-device': ui.mode === 'GAME' }">
            <div class="top-buttons">
              <button
                @click="hardwareButton('BACK', back)"
                aria-label="设备返回按钮"
                title="返回 · Esc"
              ></button
              ><button
                @click="hardwareButton('CONFIRM', confirm)"
                aria-label="设备确认按钮"
                title="确认 · Enter"
              ></button
              ><button
                @click="debug = !debug"
                aria-label="调试面板"
                title="调试 · D"
              ></button>
            </div>
            <div class="device-inner">
              <div class="device-brand">
                <span>ECHO<span class="tiny-plus">+</span></span
                ><span class="device-led"></span>
              </div>
              <div class="screen-bezel">
                <canvas
                  ref="canvas"
                  width="320"
                  height="240"
                  role="img"
                  :aria-label="`ECHO 屏幕：${statusLabel}，${ui.mode === 'LIFE' ? ui.speech : ui.timer}`"
                ></canvas>
                <div class="screen-reflection"></div>
              </div>
              <div class="device-chin">
                <span>320 × 240 <b>LCD</b></span>
                <div class="speaker"><i v-for="n in 12" :key="n"></i></div>
                <span>SEE YOU ON THE OTHER SIDE</span>
              </div>
            </div>
            <div class="side-port"></div>
          </div>
          <div class="device-shadow"></div>
          <div class="under-device">
            <span
              ><i></i>
              {{ ui.awake ? "SIGNAL STABLE" : "ESTABLISHING CONTACT" }}</span
            ><span>VIRTUAL HARDWARE · REAL INTERACTIONS</span>
          </div>

          <div class="action-bar">
            <button
              class="primary-button"
              :disabled="screen === 'life' && !ui.awake"
              @click="hardwareButton('CONFIRM', confirm)"
            >
              <span>{{ primaryLabel }}</span
              ><span class="button-key">↵</span>
            </button>
            <button
              v-if="ui.mode === 'LIFE'"
              class="secondary-button"
              :disabled="!ui.awake"
              @click="enterGame"
            >
              探索光影迷宫 <span>↗</span>
            </button>
            <button v-else class="secondary-button" @click="returnLife">
              返回桌宠 <span>↶</span>
            </button>
            <button
              v-if="screen === 'won' || (lastRun && screen === 'life')"
              class="text-button"
              @click="showStats"
            >
              本局成绩
            </button>
            <button
              v-if="['playing', 'paused', 'won'].includes(screen)"
              class="text-button"
              @click="startGame"
            >
              重新开始
            </button>
          </div>
          <p class="simulation-note">
            {{
              cloud.authenticated
                ? cloud.state?.ai_configured
                  ? "云端大脑已配置 · 游戏经历持久保存"
                  : "云端记忆已连接 · AI 未配置，使用本地临时回应"
                : "本地模式 · 登录云端控制台以同步经历"
            }}
          </p>
        </section>

        <aside class="companion-panel">
          <section class="presence-card">
            <div class="panel-label">
              <span>01 / COMPANION</span><span class="live-chip">LIVE</span>
            </div>
            <div class="companion-heading">
              <h2>
                你好，{{ cloud.state?.profile.pet_name || "ECHO"
                }}<span>。</span>
              </h2>
              <span class="mood-pill" :style="{ '--mood': ui.color }"
                ><i></i>{{ ui.label }}</span
              >
            </div>
            <p class="presence-description">一个正在感知世界的数字伙伴。</p>
            <div class="speech-block" aria-live="polite">
              <span class="quote-mark">“</span>
              <p>
                {{
                  ui.mode === "LIFE"
                    ? ui.speech || "微弱的信号正在醒来……"
                    : screen === "won"
                      ? "我们找到光了！"
                      : "和你一起，走进光的另一边。"
                }}
              </p>
              <span class="speech-source"
                >ECHO /
                {{
                  speechSource === "ark"
                    ? "云端 AI 回应"
                    : speechSource === "fallback"
                      ? "临时本地回应"
                      : "本地回应"
                }}</span
              >
            </div>
            <div class="emotion-header">
              <span>情绪频谱</span><span>TRY A FEELING</span>
            </div>
            <div class="emotions">
              <button
                v-for="(mood, key) in EMOTIONS"
                :key="key"
                :disabled="!ui.awake || ui.mode !== 'LIFE'"
                :class="{ selected: ui.mood === key }"
                :style="{ '--mood': mood.color }"
                @click="changeMood(key)"
              >
                <span>{{ mood.label }}</span
                ><small>{{ key }}</small>
              </button>
            </div>
          </section>

          <section class="controls-card">
            <div class="panel-label">
              <span>02 / VIRTUAL SENSORS</span
              ><span class="sensor-symbol">⌁</span>
            </div>
            <div class="light-header">
              <span>环境光照</span
              ><strong :class="{ dark: ui.dark }"
                >{{ ui.dark ? "DARK" : "LIGHT" }}
                <span>{{ ui.light }}</span></strong
              >
            </div>
            <div class="light-meter">
              <div :style="{ width: (ui.light / 850) * 100 + '%' }"></div>
            </div>
            <div class="touch-controls">
              <div class="dpad" aria-label="虚拟摇杆">
                <button
                  v-for="(dir, key) in DIRECTIONS"
                  :key="key"
                  :class="[key, { active: ui.tilt === key }]"
                  :aria-label="`倾斜${{ ArrowUp: '向上', ArrowDown: '向下', ArrowLeft: '向左', ArrowRight: '向右' }[key]}`"
                  @pointerdown="touchDirection($event, key)"
                  @pointerup="releasePointer"
                  @pointercancel="releasePointer"
                  @lostpointercapture="releasePointer"
                >
                  {{
                    {
                      ArrowUp: "↑",
                      ArrowDown: "↓",
                      ArrowLeft: "←",
                      ArrowRight: "→",
                    }[key]
                  }}</button
                ><span class="dpad-center">✦</span>
              </div>
              <div class="cover-control">
                <button
                  class="cover-button"
                  :class="{ covered: ui.cover }"
                  @pointerdown="touchCover"
                  @pointerup="releasePointer"
                  @pointercancel="releasePointer"
                  @lostpointercapture="releasePointer"
                  @keydown.space.stop.prevent="cover('cover-button', true)"
                  @keyup.space.stop.prevent="cover('cover-button', false)"
                  @blur="cover('cover-button', false)"
                >
                  <span>{{ ui.cover ? "◑" : "☼" }}</span
                  >{{ ui.cover ? "正在遮光" : "按住遮光" }}</button
                ><small>HOLD SPACE / TOUCH</small>
              </div>
            </div>
            <p class="controls-hint">方向键模拟倾斜，按住空格探索暗处。</p>
          </section>
        </aside>
      </div>

      <section class="game-strip">
        <div class="maze-icon">⌘</div>
        <div>
          <span class="eyebrow">THE FIRST ADVENTURE</span>
          <h3>LIGHTBOUND <span>光影迷宫</span></h3>
          <p>有些路，只有在黑暗中才能看见。</p>
        </div>
        <div class="game-strip-meta">
          <span>01 LEVEL</span><span>30–60 SEC</span><span>TILT + LIGHT</span>
        </div>
        <button
          :disabled="!ui.awake"
          @click="enterGame"
          aria-label="进入 LIGHTBOUND"
        >
          ↗
        </button>
      </section>

      <section v-if="debug" class="debug-panel" aria-label="开发者调试面板">
        <div class="panel-label">
          <span>DEVELOPER TELEMETRY / 实时模拟数据</span
          ><button class="text-button" @click="debug = false">关闭 ×</button>
        </div>
        <div class="debug-grid">
          <div>
            <span>MODE / SCREEN</span
            ><strong>{{ ui.mode }} / {{ screen }}</strong>
          </div>
          <div>
            <span>EMOTION</span><strong>{{ ui.mood }}</strong>
          </div>
          <div>
            <span>ACCELEROMETER / g</span
            ><strong>X {{ ui.x }} · Y {{ ui.y }} · Z {{ ui.z }}</strong>
          </div>
          <div>
            <span>LIGHT / 0–1023</span
            ><strong>{{ ui.light }} / {{ ui.dark ? "DARK" : "LIGHT" }}</strong>
          </div>
          <div>
            <span>PLAYER / GRID</span
            ><strong>{{ ui.player }} / LEVEL 01</strong>
          </div>
          <div>
            <span>TIME / MOVES</span
            ><strong>{{ ui.timer }} / {{ ui.moves }}</strong>
          </div>
          <div>
            <span>JOYSTICK / BUTTONS</span
            ><strong>{{ ui.joystick }} / {{ ui.buttons }}</strong>
          </div>
          <div>
            <span>NETWORK</span
            ><strong
              >{{
                cloud.online && cloud.authenticated
                  ? "CLOUD CONNECTED"
                  : "LOCAL / OFFLINE SIMULATION"
              }}
              · {{ cloud.pending }} PENDING</strong
            >
          </div>
        </div>
      </section>
    </main>
    <div
      v-if="!consoleOpen && ['playing', 'paused'].includes(screen)"
      class="mobile-game-dock"
      aria-label="手机游戏操作"
    >
      <div class="dpad" aria-label="游戏摇杆">
        <button
          v-for="(dir, key) in DIRECTIONS"
          :key="key"
          :class="[key, { active: ui.tilt === key }]"
          :aria-label="`游戏倾斜${key}`"
          @pointerdown="touchDirection($event, key)"
          @pointerup="releasePointer"
          @pointercancel="releasePointer"
          @lostpointercapture="releasePointer"
        >
          {{
            { ArrowUp: "↑", ArrowDown: "↓", ArrowLeft: "←", ArrowRight: "→" }[
              key
            ]
          }}
        </button>
        <span class="dpad-center">✦</span>
      </div>
      <button
        class="cover-button"
        :class="{ covered: ui.cover }"
        @pointerdown="touchCover"
        @pointerup="releasePointer"
        @pointercancel="releasePointer"
        @lostpointercapture="releasePointer"
      >
        <span>{{ ui.cover ? "◑" : "☼" }}</span
        >{{ ui.cover ? "正在遮光" : "按住遮光" }}
      </button>
      <button class="secondary-button dock-pause" @click="confirm">
        {{ screen === "paused" ? "继续" : "暂停" }}
      </button>
    </div>
    <footer>
      <span
        >© 2026 PROJECT ECHO <span class="footer-divider">/</span> A LITTLE
        SIGNAL OF LIFE.</span
      >
      <div>
        <span><kbd>↑↓←→</kbd> 倾斜</span><span><kbd>SPACE</kbd> 遮光</span
        ><span><kbd>↵</kbd> 确认</span><span><kbd>ESC</kbd> 返回</span
        ><span><kbd>R</kbd> 重开</span
        ><button @click="debug = !debug">
          <kbd>D</kbd> 调试 {{ debug ? "−" : "+" }}
        </button>
      </div>
    </footer>
  </div>
</template>
