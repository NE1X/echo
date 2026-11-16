import { EMOTIONS } from "../core/life.js";
import { MAP, formatTime } from "../core/game.js";

const mono = "ui-monospace, Consolas, monospace";
const sans = '"Microsoft YaHei", "PingFang SC", sans-serif';
function text(
  ctx,
  value,
  x,
  y,
  size = 10,
  color = "#c2d0ea",
  align = "left",
  font = mono,
) {
  ctx.font = `${size}px ${font}`;
  ctx.textAlign = align;
  ctx.fillStyle = color;
  ctx.fillText(value, x, y);
}
function rounded(ctx, x, y, w, h, r) {
  ctx.beginPath();
  ctx.roundRect(x, y, w, h, Math.min(r, w / 2, h / 2));
  ctx.fill();
}
function wrap(ctx, value, x, y, maxWidth, lineHeight, size = 11) {
  ctx.font = `${size}px ${sans}`;
  ctx.textAlign = "center";
  ctx.fillStyle = "#dbe5f7";
  let line = "",
    row = 0;
  for (const char of value) {
    if (ctx.measureText(line + char).width > maxWidth) {
      ctx.fillText(line, x, y + row++ * lineHeight);
      line = char;
    } else line += char;
  }
  ctx.fillText(line, x, y + row * lineHeight);
}

// Each eye is one closed luminous outline. Matching cubic segments let the
// rounded resting eye morph into a smile, a slanted brow or a relaxed eyelid.
// Coordinates are relative to eye width/height; x runs from outer to inner.
const EYE_CONTOURS = {
  smile: [
    [-0.5, -0.15],
    [-0.5, -0.36, -0.4, -0.51, -0.25, -0.51],
    [-0.08, -0.54, 0.1, -0.49, 0.25, -0.45],
    [0.41, -0.41, 0.5, -0.29, 0.5, -0.12],
    [0.51, 0.02, 0.5, 0.13, 0.45, 0.23],
    [0.41, 0.31, 0.33, 0.35, 0.24, 0.33],
    [0.08, 0.24, -0.1, 0.22, -0.25, 0.26],
    [-0.41, 0.3, -0.5, 0.2, -0.5, 0.08],
    [-0.51, 0.01, -0.5, -0.08, -0.5, -0.15],
  ],
  slant: [
    [-0.5, -0.28],
    [-0.5, -0.42, -0.46, -0.53, -0.36, -0.48],
    [-0.12, -0.38, 0.19, -0.1, 0.39, 0.06],
    [0.46, 0.12, 0.5, 0.15, 0.49, 0.22],
    [0.5, 0.31, 0.48, 0.37, 0.4, 0.4],
    [0.35, 0.46, 0.29, 0.48, 0.22, 0.48],
    [0.06, 0.5, -0.17, 0.5, -0.34, 0.45],
    [-0.46, 0.43, -0.5, 0.35, -0.5, 0.22],
    [-0.5, 0.06, -0.5, -0.13, -0.5, -0.28],
  ],
  droop: [
    [-0.5, -0.05],
    [-0.5, -0.23, -0.44, -0.35, -0.36, -0.32],
    [-0.11, -0.1, 0.13, -0.12, 0.35, -0.37],
    [0.44, -0.43, 0.5, -0.3, 0.5, -0.15],
    [0.5, 0.02, 0.48, 0.15, 0.43, 0.23],
    [0.39, 0.35, 0.3, 0.42, 0.22, 0.43],
    [0.06, 0.5, -0.16, 0.47, -0.3, 0.4],
    [-0.4, 0.35, -0.47, 0.3, -0.48, 0.19],
    [-0.51, 0.11, -0.5, 0.02, -0.5, -0.05],
  ],
};

function drawEye(ctx, w, h, shape, sign) {
  const weights = Object.keys(EYE_CONTOURS).map((key) => [key, shape[key]]);
  const total = weights.reduce((sum, [, weight]) => sum + weight, 0);
  const r = Math.min(shape.radius, w / 2, h / 2);
  if (total < 0.0001) {
    rounded(ctx, -w / 2, -h / 2, w, h, r);
    return;
  }
  const l = -w / 2,
    t = -h / 2,
    right = w / 2,
    b = h / 2;
  const k = 0.55228475;
  const line = (x1, y1, x2, y2) => [
    x1 + (x2 - x1) / 3,
    y1 + (y2 - y1) / 3,
    x1 + ((x2 - x1) * 2) / 3,
    y1 + ((y2 - y1) * 2) / 3,
    x2,
    y2,
  ];
  const rest = [
    [l, t + r],
    [l, t + r * (1 - k), l + r * (1 - k), t, l + r, t],
    line(l + r, t, right - r, t),
    [right - r * (1 - k), t, right, t + r * (1 - k), right, t + r],
    line(right, t + r, right, b - r),
    [right, b - r * (1 - k), right - r * (1 - k), b, right - r, b],
    line(right - r, b, l + r, b),
    [l + r * (1 - k), b, l, b - r * (1 - k), l, b - r],
    line(l, b - r, l, t + r),
  ];
  const contour = rest.map((segment, i) =>
    segment.map((value, j) => {
      const axis = j % 2 === 0 ? w : h;
      const blended =
        value * (1 - total) +
        weights.reduce(
          (sum, [key, weight]) => sum + EYE_CONTOURS[key][i][j] * axis * weight,
          0,
        );
      return j % 2 === 0 ? blended * sign : blended;
    }),
  );
  ctx.beginPath();
  ctx.moveTo(...contour[0]);
  for (const segment of contour.slice(1)) ctx.bezierCurveTo(...segment);
  ctx.closePath();
  ctx.fill();
}

function lifeScreen(ctx, life, time) {
  ctx.fillStyle = "#050913";
  ctx.fillRect(0, 0, 320, 240);
  if (life.age < 1.2) return;
  const opening = life.opening;
  const gradient = ctx.createRadialGradient(160, 102, 5, 160, 102, 160);
  gradient.addColorStop(0, "#11253c");
  gradient.addColorStop(1, "#050913");
  ctx.globalAlpha = opening;
  ctx.fillStyle = gradient;
  ctx.fillRect(0, 0, 320, 240);
  // Continuous geometry, with independently animated lids, breath, gaze and blink.
  const breath = Math.sin(life.motionPhase);
  const blink =
    life.blinkTime > 0
      ? Math.max(0.055, Math.abs(life.blinkTime / 0.19 - 0.5) * 2)
      : 1;
  const shape = life.shape;
  const sleepScale = life.sleeping ? 0.12 : 1;
  const color = `rgb(${shape.rgb.map(Math.round).join(",")})`;
  for (let i = 0; i < 2; i++) {
    const sign = i === 0 ? 1 : -1;
    const curious = life.emotion === "CURIOUS" && i === 1 ? 0.75 : 1;
    const happyStretch = shape.smile * Math.sin(life.motionPhase * 2) * 0.018;
    const w = (shape.width + breath * 0.7) * (1 - happyStretch * 0.45);
    const h = Math.max(
      2,
      (shape.height + breath * 1.3) *
        (1 + happyStretch) *
        opening *
        blink *
        sleepScale *
        curious,
    );
    const restingBounce =
      life.emotion === "CURIOUS" ? breath * sign * 2 : breath * 1.7;
    const bounce =
      restingBounce * (1 - shape.smile) - Math.abs(breath) * 3 * shape.smile;
    ctx.save();
    ctx.translate(160 + sign * -43 + life.gaze.x, 99 + life.gaze.y + bounce);
    ctx.rotate(
      shape.tilt * sign +
        (life.emotion === "SURPRISED" ? Math.sin(time * 20) * 0.025 : 0),
    );
    ctx.globalAlpha *= shape.opacity * (1 - shape.smile * 0.025 * (1 - breath));
    ctx.shadowColor = color;
    ctx.shadowBlur =
      shape.glow + breath * (2 - 1.2 * shape.smile - 1.5 * shape.droop);
    ctx.fillStyle = color;
    drawEye(ctx, w, h, shape, sign);
    ctx.restore();
  }
  ctx.globalAlpha = opening * (0.35 + 0.35 * shape.smile);
  ctx.fillStyle = color;
  if (shape.smile > 0.0001) {
    // The short neutral mouth unfolds into a small smile, with raised corners.
    const halfWidth = 8 + shape.smile;
    const y = 152 + breath - 1.5 * shape.smile;
    const curve = 7 * shape.smile;
    ctx.shadowColor = color;
    ctx.shadowBlur = 3 * shape.smile;
    ctx.beginPath();
    ctx.moveTo(160 - halfWidth, y);
    ctx.quadraticCurveTo(160, y + curve, 160 + halfWidth, y);
    ctx.lineTo(160 + halfWidth, y + 2);
    ctx.quadraticCurveTo(160, y + curve + 2, 160 - halfWidth, y + 2);
    ctx.closePath();
    ctx.fill();
    ctx.shadowBlur = 0;
  } else ctx.fillRect(152, 152 + breath, 16, 2);
  ctx.globalAlpha = opening;
  if (life.sleeping) text(ctx, "z", 222, 58 + Math.sin(time) * 5, 16, color);
  text(
    ctx,
    life.awake ? "E C H O  /  " + life.emotion : "S I G N A L   F O U N D",
    160,
    28,
    8,
    "#586e8a",
    "center",
  );
  wrap(ctx, life.text, 160, 184, 278, 16);
  text(
    ctx,
    life.awake ? "PRESS ENTER TO CONNECT" : "FIRST CONTACT · 001",
    160,
    228,
    7,
    "#4d6079",
    "center",
  );
  ctx.globalAlpha = 1;
}

function sprite(ctx, x, y, time, color = "#a3f5ff") {
  const bob = Math.round(Math.sin(time * 5));
  ctx.fillStyle = "#070e1d";
  ctx.fillRect(x - 7, y + 6, 14, 3);
  ctx.shadowColor = "#54d8ff";
  ctx.shadowBlur = 9;
  ctx.fillStyle = "#6b71e2";
  ctx.fillRect(x - 6, y - 7 + bob, 12, 13);
  ctx.fillRect(x - 8, y - 4 + bob, 16, 7);
  ctx.shadowBlur = 0;
  ctx.fillStyle = color;
  ctx.fillRect(x - 5, y - 6 + bob, 10, 11);
  ctx.fillStyle = "#0c2341";
  ctx.fillRect(x - 4, y - 3 + bob, 3, 4);
  ctx.fillRect(x + 1, y - 3 + bob, 3, 4);
  ctx.fillStyle = "#fff";
  ctx.fillRect(x - 5, y - 6 + bob, 2, 2);
}

function gameScreen(ctx, game, sensors, time) {
  ctx.fillStyle = "#070a16";
  ctx.fillRect(0, 0, 320, 240);
  const dim = 1 - sensors.light / 900;
  MAP.forEach((row, y) =>
    [...row].forEach((tile, x) => {
      const px = x * 20,
        py = y * 20;
      if (tile === "#") {
        ctx.fillStyle = "#12162b";
        ctx.fillRect(px, py, 20, 20);
        ctx.fillStyle = "#222a47";
        ctx.fillRect(px, py, 20, 1);
        ctx.fillRect(px, py, 1, 20);
        ctx.fillStyle = "#0a0d1c";
        ctx.fillRect(px + 1, py + 18, 19, 2);
        if ((x * 3 + y * 7) % 9 === 0) {
          ctx.fillStyle = "#393664";
          ctx.fillRect(px + 7, py + 8, 5, 2);
        }
      } else {
        ctx.fillStyle = dim > 0.5 ? "#090f20" : "#0c1326";
        ctx.fillRect(px, py, 20, 20);
        ctx.fillStyle = "#1b2640";
        ctx.fillRect(px + 9, py + 9, 1, 1);
      }
      if (tile === "G") {
        const open = sensors.dark;
        ctx.shadowColor = open ? "#64f5df" : "#a581ff";
        ctx.shadowBlur = open ? 10 + Math.sin(time * 5) * 3 : 4;
        ctx.strokeStyle = open ? "#5bf2db" : "#9c78ff";
        ctx.lineWidth = 1;
        ctx.strokeRect(px + 2, py + 2, 16, 16);
        ctx.fillStyle = open ? "#5bf2db" : "#7351bc";
        if (!open) {
          for (let n = 4; n < 18; n += 4) ctx.fillRect(px + n, py + 3, 2, 14);
        } else {
          ctx.fillRect(px + 8, py + 8, 4, 4);
          ctx.globalAlpha = 0.07;
          ctx.fillRect(px, py, 20, 20);
          ctx.globalAlpha = 1;
        }
        ctx.shadowBlur = 0;
      }
      if (tile === "S") {
        ctx.strokeStyle = "#344e78";
        ctx.strokeRect(px + 3, py + 3, 14, 14);
      }
      if (tile === "E") {
        ctx.shadowColor = "#69ffd9";
        ctx.shadowBlur = 9 + Math.sin(time * 4) * 4;
        ctx.strokeStyle = "#64e7cd";
        ctx.strokeRect(px + 3, py + 2, 14, 16);
        ctx.strokeRect(px + 6, py + 5, 8, 10);
        ctx.shadowBlur = 0;
        ctx.fillStyle = "#8effdf";
        ctx.fillRect(px + 9, py + 8, 2, 4);
      }
    }),
  );
  sprite(
    ctx,
    game.visual.x * 20 + 10 + (game.bump > 0 ? Math.sin(time * 70) * 2 : 0),
    game.visual.y * 20 + 10,
    time,
  );
  ctx.fillStyle = "#090e1e";
  ctx.fillRect(0, 0, 320, 18);
  ctx.fillRect(0, 220, 320, 20);
  text(ctx, "LB / SECTOR 01", 9, 12, 8, "#b3a0ed");
  text(ctx, formatTime(game.elapsed), 309, 12, 9, "#c7e4ff", "right");
  text(
    ctx,
    sensors.dark ? "● DARK / GATES OPEN" : "○ LIGHT / GATES SEALED",
    9,
    233,
    7,
    sensors.dark ? "#6ff2d4" : "#8f9ab9",
  );
  text(ctx, `${game.moves} STEPS`, 309, 233, 7, "#687f9d", "right");
  if (game.noticeTime > 0) {
    ctx.fillStyle = "#0c1329ee";
    ctx.fillRect(40, 194, 240, 20);
    text(ctx, game.notice, 160, 208, 10, "#ded4ff", "center", sans);
  }
}

function overlay(ctx, label, title, subtitle) {
  ctx.fillStyle = "#070b18ed";
  ctx.fillRect(0, 0, 320, 240);
  text(ctx, label, 160, 35, 8, "#8b7ab3", "center");
  text(ctx, title, 160, 73, 23, "#dfebff", "center");
  if (subtitle) text(ctx, subtitle, 160, 94, 10, "#7a8fab", "center", sans);
}
export function renderCanvas(ctx, state, time) {
  const { screen, life, game, sensors, menuIndex, lastRun } = state;
  ctx.clearRect(0, 0, 320, 240);
  ctx.imageSmoothingEnabled = false;
  if (["life", "menu"].includes(screen)) lifeScreen(ctx, life, time);
  else gameScreen(ctx, game, sensors, time);
  if (screen === "menu") {
    overlay(ctx, "ECHO / EXPLORER", "去哪里？", "↑ ↓ 选择 · ENTER 确认");
    ["LIGHTBOUND  光影迷宫", "打个招呼", "返回陪伴"].forEach((item, i) => {
      if (menuIndex === i) {
        ctx.fillStyle = "#24213f";
        rounded(ctx, 35, 114 + i * 30, 250, 27, 4);
      }
      text(
        ctx,
        `${menuIndex === i ? "›" : " "}  ${item}`,
        53,
        132 + i * 30,
        11,
        menuIndex === i ? "#d1beff" : "#7484a4",
        "left",
        sans,
      );
    });
  }
  if (screen === "title") {
    overlay(ctx, "ECHO ORIGINAL / 001", "LIGHTBOUND", "光 影 迷 宫");
    ctx.strokeStyle = "#6150a0";
    ctx.strokeRect(133, 112, 54, 62);
    ctx.strokeStyle = "#8f7bcf";
    ctx.strokeRect(139, 118, 42, 56);
    sprite(ctx, 160, 151, time);
    text(
      ctx,
      "在光与暗之间，找到回来的路。",
      160,
      196,
      10,
      "#aaa0c7",
      "center",
      sans,
    );
    text(ctx, "ENTER / 查看操作", 160, 225, 9, "#b1e4fa", "center", sans);
  }
  if (screen === "tutorial") {
    overlay(ctx, "HOW TO PLAY", "走进暗处", "");
    [
      ["01", "方向键 / 摇杆", "倾斜终端，移动 ECHO"],
      ["02", "按住 SPACE / 遮光", "光照变暗，紫色暗门开启"],
      ["03", "寻找青色出口", "持续遮光穿门，再松开"],
    ].forEach(([n, a, b], i) => {
      text(ctx, n, 28, 108 + i * 37, 9, "#a287ef");
      text(ctx, a, 54, 107 + i * 37, 11, "#d4dff2", "left", sans);
      text(ctx, b, 54, 122 + i * 37, 9, "#778eae", "left", sans);
    });
    text(ctx, "ENTER / 开始探索", 160, 231, 9, "#91e5e8", "center", sans);
  }
  if (screen === "paused") {
    overlay(ctx, "SIGNAL ON HOLD", "已暂停", "计时与移动已停止");
    text(
      ctx,
      "ENTER 继续 · ESC 返回桌宠",
      160,
      145,
      11,
      "#c6b2f6",
      "center",
      sans,
    );
    text(ctx, "R 重新开始本局", 160, 179, 10, "#788ba8", "center", sans);
  }
  if (screen === "won") {
    overlay(
      ctx,
      "LIGHTBOUND / COMPLETE",
      "找到光了。",
      "谢谢你，带我走过黑暗。",
    );
    for (let i = 0; i < 26; i++) {
      ctx.fillStyle = i % 2 ? "#79f5df" : "#a98af1";
      const x = (i * 71 + Math.sin(i) * 8) % 320,
        y = (time * (11 + (i % 5)) + i * 41) % 240;
      ctx.fillRect(x, y, 2, 2);
    }
    sprite(ctx, 160, 133, time);
    text(
      ctx,
      `${game.elapsed.toFixed(1)} s    /    ${game.moves} STEPS`,
      160,
      176,
      12,
      "#cce4ff",
      "center",
    );
    text(
      ctx,
      "ENTER 返回桌宠 · R 再来一次",
      160,
      218,
      10,
      "#ac98d8",
      "center",
      sans,
    );
  }
  if (screen === "stats") {
    overlay(
      ctx,
      "SESSION RECORD / VOLATILE",
      "本局成绩",
      "只保留在当前页面会话中",
    );
    const run = lastRun || game.snapshot();
    [
      ["结果", run.completed ? "已通关" : "中途返回"],
      ["用时", run.seconds.toFixed(1) + " s"],
      ["移动", run.moves + " 步"],
      ["暗门", run.usedDoor ? `已穿过 ${run.doorsCrossed} 道` : "尚未穿过"],
    ].forEach(([a, b], i) => {
      text(ctx, a, 47, 122 + i * 23, 10, "#7890ab", "left", sans);
      text(ctx, b, 273, 122 + i * 23, 11, "#d8e0f8", "right", sans);
    });
    text(ctx, "ESC / 返回", 160, 230, 9, "#9c91bd", "center", sans);
  }
  // Very subtle LCD scan lines, contained entirely in the logical display.
  ctx.fillStyle = "#0000000a";
  for (let y = 0; y < 240; y += 2) ctx.fillRect(0, y, 320, 1);
}
