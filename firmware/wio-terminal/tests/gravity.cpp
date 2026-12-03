#include "GravityShift.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <queue>
#include <vector>
#include <string>
#include <cstring>
using namespace echo;
int key(GravityPosition p) {
    return p.cell | (p.cores << 8) | (p.switches << 12) | (p.won ? 1 << 16 : 0);
}
struct Node {
    GravityPosition p;
    std::string path;
    std::vector<int> edges;
};
void mechanismChecks() {
    char map[193];
    memset(map, '#', 192);
    map[192] = 0;
    for (int i = 17; i <= 30; ++i)
        map[i] = '.';
    map[17] = 'S';
    map[18] = 'o';
    map[19] = 'A';
    map[20] = 'a';
    map[21] = 'D';
    map[23] = '!';
    map[27] = 'E';
    GravityLevel l{"FIXTURE", "", map, 1, 1, 1};
    auto p = gravityStart(l);
    auto blocked = gravityStep(l, p, Direction::Left);
    assert(!blocked.entered && blocked.stopped);
    auto core = gravityStep(l, p, Direction::Right);
    assert(core.next.cores == 1 && core.motion == Motion::COLLECT);
    auto anchor = gravityStep(l, core.next, Direction::Right);
    assert(anchor.stopped && anchor.motion == Motion::ANCHOR);
    auto sw = gravityStep(l, anchor.next, Direction::Right);
    assert(sw.next.switches == 1 && !sw.stopped);
    assert(gravityStep(l, sw.next, Direction::Right).entered);
    auto closed = sw.next;
    closed.switches = 0;
    assert(!gravityStep(l, closed, Direction::Right).entered);
    auto hazard = sw.next;
    hazard.cell = 22;
    auto hit = gravityStep(l, hazard, Direction::Right);
    assert(hit.motion == Motion::DAMAGE && hit.stopped && hit.next.cell == 17 &&
           hit.next.cores == 1 && hit.next.switches == 1);
    auto exit = hit.next;
    exit.cell = 26;
    assert(gravityStep(l, exit, Direction::Right).next.won);
    exit.cores = 0;
    assert(!gravityStep(l, exit, Direction::Right).next.won);
    GravityShift game;
    game.start(0);
    game.update(120);
    game.command(Direction::Right);
    game.pause();
    game.update(5000);
    assert(game.stats.durationMs == 120);
    game.resume();
    assert(game.state == GravityState::MOVING);
    game.sensorFault();
    game.update(2000);
    assert(game.stats.durationMs == 120);
    game.resume();
    assert(game.state == GravityState::MOVING);
    game.start(0);
    assert(game.stats.instructions == 0 && game.position.cores == 0);
    puts("PASS: collision/core/anchor departure/switch/gate/hazard "
         "retention/exit/pause/fault/reset fixtures.");
}
int main() {
    mechanismChecks();
    for (int level = 0; level < 5; ++level) {
        const auto &l = GravityLevels[level];
        std::map<int, int> seen;
        std::vector<Node> nodes;
        nodes.push_back({gravityStart(l), "", {}});
        seen[key(nodes[0].p)] = 0;
        std::string solution;
        for (size_t i = 0; i < nodes.size(); ++i) {
            auto p = nodes[i].p;
            auto path = nodes[i].path;
            if (p.won) {
                if (solution.empty())
                    solution = path;
                continue;
            }
            for (int d = 1; d <= 4; ++d) {
                auto t = p;
                for (int steps = 0; steps < 193; ++steps) {
                    auto s = gravityStep(l, t, static_cast<Direction>(d));
                    t = s.next;
                    if (s.stopped)
                        break;
                    assert(steps < 192);
                }
                int k = key(t);
                if (!seen.count(k)) {
                    seen[k] = nodes.size();
                    nodes.push_back({t, path + "UDLR" [d - 1], {}});
                }
                nodes[i].edges.push_back(seen[k]);
            }
        }
        assert(!solution.empty());
        std::vector<std::vector<int>> reverse(nodes.size());
        std::queue<int> q;
        std::vector<bool> win(nodes.size());
        for (size_t i = 0; i < nodes.size(); ++i) {
            for (auto j : nodes[i].edges)
                reverse[j].push_back(i);
            if (nodes[i].p.won) {
                win[i] = true;
                q.push(i);
            }
        }
        while (!q.empty()) {
            int i = q.front();
            q.pop();
            for (auto j : reverse[i])
                if (!win[j]) {
                    win[j] = true;
                    q.push(j);
                }
        }
        for (auto w : win)
            assert(w && "Unrecoverable reachable state");
        printf("L%d %-18s states=%zu optimal=%zu path=%s\n", level + 1, l.name, nodes.size(),
               solution.size(), solution.c_str());
        assert(solution.size() == l.par);
        GravityShift game;
        game.start(level);
        game.tilt(Direction::Right);
        assert(game.stats.instructions == 0);
        for (auto c : solution) {
            game.tilt(Direction::Neutral);
            game.tilt(static_cast<Direction>(std::string(" UDLR").find(c)));
            auto count = game.stats.instructions;
            game.tilt(Direction::Left);
            assert(game.stats.instructions == count);
            while (game.state == GravityState::MOVING)
                game.update(80);
        }
        assert(game.position.won);
        assert(game.rating() == 3);
    }
    puts("All five levels: runtime replay, optimality and every reachable state verified.");
}
