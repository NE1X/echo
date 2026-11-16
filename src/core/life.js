export const EMOTIONS = {
  CALM: {
    label: "平静",
    color: "#89d9ff",
    width: 44,
    height: 49,
    tilt: 0,
    lid: 0,
    radius: 18,
    line: "你在这里，感觉就很好。",
  },
  HAPPY: {
    label: "开心",
    color: "#8cebd4",
    width: 44,
    height: 40,
    tilt: 0,
    radius: 20,
    smile: 1,
    glow: 11,
    opacity: 1,
    line: "见到你，今天也亮起来了！",
  },
  CURIOUS: {
    label: "好奇",
    color: "#bd9dff",
    width: 40,
    height: 56,
    tilt: -0.1,
    lid: 0,
    radius: 18,
    line: "光的另一边，会藏着什么呢？",
  },
  ANGRY: {
    label: "生气",
    color: "#ff839c",
    width: 49,
    height: 28,
    tilt: 0,
    radius: 11,
    slant: 1,
    glow: 15,
    line: "哼……让我自己待一小会儿。",
  },
  SLEEPY: {
    label: "困倦",
    color: "#8b95c6",
    width: 48,
    height: 14,
    tilt: 0,
    radius: 10,
    droop: 1,
    glow: 7.5,
    opacity: 0.82,
    line: "有点暗了……我想眯一会儿。",
  },
  SURPRISED: {
    label: "惊讶",
    color: "#ffd995",
    width: 38,
    height: 65,
    tilt: 0,
    lid: 0,
    radius: 19,
    line: "哇！刚才发生了什么？",
  },
};
const EYE_DEFAULTS = { smile: 0, slant: 0, droop: 0, glow: 18, opacity: 1 };
export class DigitalLife {
  constructor() {
    this.age = 0;
    this.idle = 0;
    this.darkTime = 0;
    this.sleeping = false;
    this.emotion = "CALM";
    this.hold = 0;
    this.speech = "";
    this.speechTime = 0;
    this.blinkIn = 3;
    this.blinkTime = 0;
    this.gaze = { x: 0, y: 0 };
    this.gazeTarget = { x: 0, y: 0 };
    this.gazeIn = 2;
    this.lastShake = 0;
    this.shape = { ...EYE_DEFAULTS, ...EMOTIONS.CALM, rgb: [137, 217, 255] };
    this.motionPhase = 0;
  }
  get awake() {
    return this.age >= 8.5;
  }
  get opening() {
    return Math.min(1, Math.max(0, (this.age - 1.2) / 2.6));
  }
  get text() {
    if (this.age < 4.2) return "";
    if (this.age < 6.3) return "……这里是哪里？";
    if (!this.awake) return "我能感觉到你。";
    if (this.speechTime > 0) return this.speech;
    return this.sleeping ? "Z z z ……" : EMOTIONS[this.emotion].line;
  }
  interact() {
    this.idle = 0;
    if (this.sleeping) {
      this.sleeping = false;
      this.setEmotion("CURIOUS");
      this.say("嗯？你回来了。");
    }
  }
  say(text, seconds = 9) {
    this.speech = text;
    this.speechTime = seconds;
  }
  setEmotion(emotion, seconds = 7) {
    if (!EMOTIONS[emotion]) return;
    this.emotion = emotion;
    this.hold = seconds;
  }
  update(dt, sensors, active = true) {
    this.age += dt;
    this.speechTime = Math.max(0, this.speechTime - dt);
    if (!active) this.lastShake = sensors.shakeId;
    if (active && this.awake) {
      this.idle =
        sensors.directionKey || sensors.covers.size ? 0 : this.idle + dt;
      this.hold = Math.max(0, this.hold - dt);
      this.darkTime = sensors.dark
        ? this.darkTime + dt
        : Math.max(0, this.darkTime - dt * 2);
      if (sensors.shakeId !== this.lastShake) {
        this.lastShake = sensors.shakeId;
        this.setEmotion("SURPRISED", 4);
        this.say(EMOTIONS.SURPRISED.line, 4);
      }
      if (this.idle > 75) {
        this.sleeping = true;
        this.emotion = "SLEEPY";
      } else if (this.hold === 0) {
        this.emotion =
          this.darkTime > 5
            ? "SLEEPY"
            : Math.abs(sensors.accel.x) + Math.abs(sensors.accel.y) > 0.5
              ? "CURIOUS"
              : "CALM";
      }
    }
    const target = EMOTIONS[this.emotion];
    this.motionPhase +=
      dt *
      {
        CALM: 2.1,
        HAPPY: 3.8,
        CURIOUS: 2.7,
        ANGRY: 5.5,
        SLEEPY: 1.1,
        SURPRISED: 7,
      }[this.emotion];
    const rgb = target.color
      .match(/[a-f0-9]{2}/gi)
      .map((part) => parseInt(part, 16));
    this.shape.rgb = this.shape.rgb.map(
      (value, i) => value + (rgb[i] - value) * (1 - Math.exp(-dt * 5)),
    );
    for (const key of [
      "width",
      "height",
      "tilt",
      "radius",
      ...Object.keys(EYE_DEFAULTS),
    ])
      this.shape[key] +=
        ((target[key] ?? EYE_DEFAULTS[key]) - this.shape[key]) *
        (1 - Math.exp(-dt * 5));
    this.blinkIn -= dt;
    this.blinkTime = Math.max(0, this.blinkTime - dt);
    if (this.blinkIn < 0) {
      this.blinkTime = 0.19;
      this.blinkIn = 2.4 + Math.random() * 4.2;
    }
    this.gazeIn -= dt;
    if (this.gazeIn < 0) {
      this.gazeTarget = {
        x: (Math.random() - 0.5) * 8,
        y: (Math.random() - 0.5) * 5,
      };
      this.gazeIn = 1.8 + Math.random() * 3;
    }
    this.gaze.x +=
      (sensors.accel.x * 14 + this.gazeTarget.x - this.gaze.x) *
      (1 - Math.exp(-dt * 6));
    this.gaze.y +=
      (sensors.accel.y * 10 + this.gazeTarget.y - this.gaze.y) *
      (1 - Math.exp(-dt * 6));
  }
}
