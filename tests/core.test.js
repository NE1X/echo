import test from "node:test";
import assert from "node:assert/strict";
import {
  MAP,
  LightboundGame,
  tileAt,
  walkable,
  gameResponse,
  STEP_SECONDS,
} from "../src/core/game.js";
import { VirtualSensors } from "../src/core/sensors.js";
import { DigitalLife, EMOTIONS } from "../src/core/life.js";

function pathToExit(dark) {
  const queue = [[[1, 1]]],
    seen = new Set(["1,1"]);
  while (queue.length) {
    const path = queue.shift(),
      [x, y] = path.at(-1);
    if (tileAt(x, y) === "E") return path;
    for (const [dx, dy] of [
      [1, 0],
      [-1, 0],
      [0, 1],
      [0, -1],
    ]) {
      const nx = x + dx,
        ny = y + dy,
        key = `${nx},${ny}`;
      if (walkable(nx, ny, dark) && !seen.has(key)) {
        seen.add(key);
        queue.push([...path, [nx, ny]]);
      }
    }
  }
  return null;
}
test("16×12 level: no bright route, complete dark route crosses both gates", () => {
  assert.equal(MAP.length, 12);
  assert.ok(MAP.every((row) => row.length === 16));
  assert.equal(pathToExit(false), null);
  const path = pathToExit(true);
  assert.equal(path.length, 63);
  const game = new LightboundGame();
  game.start();
  assert.equal(game.move(1, 0, false), false, "start is blocked by a wall");
  for (let i = 1; i < path.length; i++) {
    game.update(STEP_SECONDS + 0.001, { dark: true });
    const [x, y] = path[i],
      [px, py] = path[i - 1];
    assert.equal(game.move(x - px, y - py, true), true);
  }
  assert.equal(game.status, "won");
  assert.equal(game.moves, 62);
  assert.equal(game.doorsCrossed.size, 2);
  assert.equal(game.snapshot().completed, true);
  assert.equal(game.usedDoor, true);
  const seconds = game.elapsed;
  game.update(9, { dark: true });
  assert.equal(game.elapsed, seconds);
});
test("releasing light inside gate returns to entry without claiming a crossing", () => {
  const game = new LightboundGame();
  game.start();
  const path = pathToExit(true);
  for (let i = 1; i < path.length; i++) {
    game.update(0.5, { dark: true });
    const [x, y] = path[i],
      [px, py] = path[i - 1];
    game.move(x - px, y - py, true);
    if (tileAt(x, y) === "G") {
      assert.equal(game.usedDoor, false);
      game.update(0.01, { dark: false });
      assert.deepEqual(game.player, { x: px, y: py });
      assert.equal(game.usedDoor, false);
      game.cooldown = 0;
      assert.equal(game.move(x - px, y - py, false), false);
      return;
    }
  }
  assert.fail("expected gate");
});
test("pause freezes timer; reset clears run state", () => {
  const game = new LightboundGame();
  game.start();
  game.update(3, { dark: false });
  game.move(0, 1, false);
  game.status = "paused";
  game.update(20, { dark: false });
  assert.equal(game.elapsed, 3);
  assert.equal(game.move(0, 1, false), false);
  game.start();
  assert.equal(game.moves, 0);
  assert.equal(game.elapsed, 0);
  assert.equal(game.usedDoor, false);
  assert.deepEqual(game.player, { x: 1, y: 1 });
});
test("sensor light and acceleration reflect actual input and release", () => {
  const sensor = new VirtualSensors();
  sensor.cover("space", true);
  sensor.direction("key", "ArrowLeft", true);
  sensor.update(1);
  assert.equal(sensor.dark, true);
  assert.ok(sensor.accel.x < -0.7);
  assert.ok(
    Math.abs(
      sensor.accel.x ** 2 + sensor.accel.y ** 2 + sensor.accel.z ** 2 - 1,
    ) < 0.001,
  );
  sensor.releaseAll();
  sensor.update(1);
  assert.equal(sensor.dark, false);
  assert.ok(Math.abs(sensor.accel.x) < 0.01);
  assert.equal(sensor.joystick, "CENTER");
});
test("touch and keyboard inputs can coexist; rapid reversals signal shaking", () => {
  const sensor = new VirtualSensors();
  sensor.cover("keyboard", true);
  sensor.cover("touch", true);
  sensor.cover("keyboard", false);
  sensor.update(1);
  assert.equal(sensor.dark, true);
  ["ArrowLeft", "ArrowRight", "ArrowLeft", "ArrowRight"].forEach((key, i) =>
    sensor.direction("key", key, true, i * 100),
  );
  assert.equal(sensor.shakeId, 1);
});
test("wake, six emotions, darkness, shake, idle sleep and wake interaction", () => {
  const life = new DigitalLife(),
    sensor = new VirtualSensors();
  assert.equal(life.opening, 0);
  life.update(5, sensor);
  assert.equal(life.text, "……这里是哪里？");
  life.update(2, sensor);
  assert.equal(life.text, "我能感觉到你。");
  life.update(2, sensor);
  assert.equal(life.awake, true);
  for (const mood of Object.keys(EMOTIONS)) {
    life.setEmotion(mood);
    assert.equal(life.emotion, mood);
  }
  life.hold = 0;
  sensor.dark = true;
  life.update(6, sensor);
  assert.equal(life.emotion, "SLEEPY");
  sensor.shakeId++;
  life.update(0.01, sensor);
  assert.equal(life.emotion, "SURPRISED");
  life.update(76, sensor);
  assert.equal(life.sleeping, true);
  life.interact();
  assert.equal(life.sleeping, false);
  assert.equal(life.idle, 0);
  sensor.shakeId++;
  life.update(0.1, sensor, false);
  life.setEmotion("HAPPY");
  life.say("我们找到出口了。");
  life.update(0.1, sensor);
  assert.equal(
    life.emotion,
    "HAPPY",
    "game shaking must not overwrite the return response",
  );
  assert.equal(life.text, "我们找到出口了。");
  sensor.direction("held", "ArrowLeft", true);
  life.update(80, sensor);
  assert.equal(life.sleeping, false, "holding an input is still interaction");
});
test("local responses do not invent game events; snapshots survive reset", () => {
  const game = new LightboundGame();
  game.start();
  const run = game.snapshot("abandoned");
  game.start();
  assert.equal(run.moves, 0);
  assert.equal(run.result, "abandoned");
  assert.match(gameResponse(run), /还没有出发/);
  assert.match(gameResponse({ ...run, moves: 4 }), /还没有穿过暗门/);
  assert.match(gameResponse({ ...run, usedDoor: true }), /还没有找到出口/);
  assert.match(
    gameResponse({
      ...run,
      completed: true,
      usedDoor: true,
      seconds: 35.5,
      moves: 62,
    }),
    /35.5 秒，走了 62 步/,
  );
});
