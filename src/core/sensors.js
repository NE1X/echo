export const DIRECTIONS = {
  ArrowUp: { x: 0, y: -1 },
  ArrowDown: { x: 0, y: 1 },
  ArrowLeft: { x: -1, y: 0 },
  ArrowRight: { x: 1, y: 0 },
};

// Independent virtual hardware. Multiple input sources may hold the same control.
export class VirtualSensors {
  constructor() {
    this.directions = new Map();
    this.covers = new Set();
    this.buttons = new Set();
    this.accel = { x: 0, y: 0, z: 1 };
    this.light = 850;
    this.dark = false;
    this.joystick = "CENTER";
    this.shakeId = 0;
    this.lastVector = { x: 0, y: 0 };
    this.reversals = [];
  }
  direction(source, key, pressed, now = performance.now()) {
    if (pressed && DIRECTIONS[key]) {
      const vector = DIRECTIONS[key];
      if (vector.x * this.lastVector.x + vector.y * this.lastVector.y < 0) {
        this.reversals = this.reversals.filter((t) => now - t < 1100);
        this.reversals.push(now);
        if (this.reversals.length >= 3) {
          this.shakeId++;
          this.reversals = [];
        }
      }
      this.lastVector = vector;
      this.directions.delete(source);
      this.directions.set(source, key);
    } else this.directions.delete(source);
    this.joystick =
      this.directionKey?.replace("Arrow", "").toUpperCase() || "CENTER";
  }
  get directionKey() {
    return [...this.directions.values()].at(-1) || null;
  }
  get vector() {
    return DIRECTIONS[this.directionKey] || { x: 0, y: 0 };
  }
  cover(source, pressed) {
    pressed ? this.covers.add(source) : this.covers.delete(source);
  }
  button(name, pressed) {
    pressed ? this.buttons.add(name) : this.buttons.delete(name);
  }
  releaseAll() {
    this.directions.clear();
    this.covers.clear();
    this.buttons.clear();
    this.joystick = "CENTER";
  }
  update(dt) {
    const follow = 1 - Math.exp(-dt * 14);
    this.accel.x += (this.vector.x * 0.78 - this.accel.x) * follow;
    this.accel.y += (this.vector.y * 0.78 - this.accel.y) * follow;
    this.accel.z = Math.sqrt(
      Math.max(0, 1 - this.accel.x ** 2 - this.accel.y ** 2),
    );
    this.light +=
      ((this.covers.size ? 25 : 850) - this.light) * (1 - Math.exp(-dt * 9));
    // Hysteresis avoids repeated door switching around the threshold.
    if (this.light < 250) this.dark = true;
    else if (this.light > 350) this.dark = false;
  }
}
