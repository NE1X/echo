export const MAP = Object.freeze([
  "################",
  "#S#........G..##",
  "#.###.#######.##",
  "#...#.#....G#.##",
  "###.#.#.###.#.##",
  "#.#...#.#...#.##",
  "#.#####.#.###.##",
  "#.......#.#...##",
  "#.#######.#.####",
  "#......E#.....##",
  "################",
  "################",
]);
export const STEP_SECONDS = 0.42;
export const tileAt = (x, y) => MAP[y]?.[x] || "#";
export const walkable = (x, y, dark) =>
  tileAt(x, y) !== "#" && (tileAt(x, y) !== "G" || dark);
export const formatTime = (value) =>
  `${Math.floor(value / 60)
    .toString()
    .padStart(2, "0")}:${Math.floor(value % 60)
    .toString()
    .padStart(2, "0")}`;

export class LightboundGame {
  constructor() {
    this.reset();
  }
  reset() {
    this.player = { x: 1, y: 1 };
    this.visual = { ...this.player };
    this.safeTile = { ...this.player };
    this.elapsed = 0;
    this.moves = 0;
    this.usedDoor = false;
    this.doorsCrossed = new Set();
    this.pendingDoor = null;
    this.status = "ready";
    this.cooldown = 0;
    this.bump = 0;
    this.notice = "";
    this.noticeTime = 0;
  }
  start() {
    this.reset();
    this.status = "playing";
  }
  snapshot(result = this.status) {
    return Object.freeze({
      completed: result === "won",
      seconds: this.elapsed,
      usedDoor: this.usedDoor,
      doorsCrossed: this.doorsCrossed.size,
      moves: this.moves,
      result,
    });
  }
  update(dt, sensors) {
    if (this.status !== "playing") return;
    this.elapsed += dt;
    this.cooldown = Math.max(0, this.cooldown - dt);
    this.bump = Math.max(0, this.bump - dt);
    this.noticeTime = Math.max(0, this.noticeTime - dt);
    if (!sensors.dark && tileAt(this.player.x, this.player.y) === "G") {
      // A closing door returns ECHO to the entry tile, never into a wall.
      this.player = { ...this.safeTile };
      this.pendingDoor = null;
      this.notice = "暗门关闭 · 请持续遮光";
      this.noticeTime = 2;
    }
    const follow = 1 - Math.exp(-dt * 24);
    this.visual.x += (this.player.x - this.visual.x) * follow;
    this.visual.y += (this.player.y - this.visual.y) * follow;
  }
  move(dx, dy, dark) {
    if (
      this.status !== "playing" ||
      this.cooldown > 0 ||
      Math.abs(dx) + Math.abs(dy) !== 1
    )
      return false;
    this.cooldown = STEP_SECONDS;
    const x = this.player.x + dx,
      y = this.player.y + dy;
    if (!walkable(x, y, dark)) {
      this.bump = 0.18;
      if (tileAt(x, y) === "G") {
        this.notice = "按住 SPACE / 遮光键";
        this.noticeTime = 2;
      }
      return false;
    }
    const old = { ...this.player };
    if (tileAt(x, y) === "G") {
      this.safeTile = old;
      this.pendingDoor = { key: `${x},${y}`, entry: old };
    } else if (this.pendingDoor) {
      // Count a crossing only after leaving the opposite side, not on entry.
      if (x !== this.pendingDoor.entry.x || y !== this.pendingDoor.entry.y) {
        this.usedDoor = true;
        this.doorsCrossed.add(this.pendingDoor.key);
      }
      this.pendingDoor = null;
    }
    this.player = { x, y };
    this.moves++;
    if (tileAt(x, y) === "E") this.status = "won";
    return true;
  }
}

// Local templates use only this run's verified facts. Nothing persists on reload.
export function gameResponse(run) {
  if (!run) return "要一起去看看光的另一边吗？";
  if (run.completed && run.usedDoor)
    return `你刚才帮我打开了暗门！我们用了 ${run.seconds.toFixed(1)} 秒，走了 ${run.moves} 步。原来黑暗中还有一条路。`;
  if (run.completed)
    return `我们找到出口了，用了 ${run.seconds.toFixed(1)} 秒！`;
  if (run.usedDoor) return "我们穿过了暗门，还没有找到出口。下次继续探索吧。";
  if (run.moves > 0)
    return `刚才一起走了 ${run.moves} 步。我们还没有穿过暗门，再试一次好吗？`;
  return "刚才还没有出发。我会在这里等你。";
}
