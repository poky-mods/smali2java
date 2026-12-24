#include "s2j/cfg.hpp"

#include <algorithm>
#include <functional>
#include <queue>
#include <set>

namespace s2j {

namespace {
bool isTerminator(Op op) {
    const OpInfo& info = opInfo(op);
    return info.category == OpCategory::Return || info.category == OpCategory::Throw ||
           info.category == OpCategory::Branch || info.category == OpCategory::Switch;
}
}  // namespace

void CFG::addEdge(int from, int to) {
    if (from < 0 || to < 0 || from >= static_cast<int>(blocks_.size()) ||
        to >= static_cast<int>(blocks_.size()) || from == to) return;
    auto& s = blocks_[from].succ;
    if (std::find(s.begin(), s.end(), to) == s.end()) s.push_back(to);
    auto& p = blocks_[to].pred;
    if (std::find(p.begin(), p.end(), from) == p.end()) p.push_back(from);
}

void CFG::build(const MethodIR& ir) {
    blocks_.clear();
    leaderToBlock_.clear();
    rpo_.clear();
    int n = static_cast<int>(ir.insns.size());
    if (n == 0) {
        Block b;
        b.id = 0;
        b.begin = b.end = 0;
        blocks_.push_back(b);
        entry_ = 0;
        return;
    }
    std::set<int> leaders;
    leaders.insert(0);
    for (int i = 0; i < n; ++i) {
        const Insn& ins = ir.insns[i];
        const OpInfo& info = opInfo(ins.op);
        if (info.hasBranch && ins.target >= 0 && ins.target < n) leaders.insert(ins.target);
        if (info.hasSwitch && ins.dataIndex >= 0 && ins.dataIndex < static_cast<int>(ir.switches.size())) {
            for (int t : ir.switches[ins.dataIndex].targets) {
                if (t >= 0 && t < n) leaders.insert(t);
            }
        }
        if (isTerminator(ins.op) && i + 1 < n) leaders.insert(i + 1);
    }
    for (const auto& tr : ir.tries) {
        if (tr.start >= 0 && tr.start < n) leaders.insert(tr.start);
        if (tr.end >= 0 && tr.end < n) leaders.insert(tr.end);
        if (tr.handler >= 0 && tr.handler < n) leaders.insert(tr.handler);
    }

    std::vector<int> ls(leaders.begin(), leaders.end());
    for (size_t i = 0; i < ls.size(); ++i) {
        Block b;
        b.id = static_cast<int>(i);
        b.begin = ls[i];
        b.end = (i + 1 < ls.size()) ? ls[i + 1] : n;
        leaderToBlock_[b.begin] = b.id;
        blocks_.push_back(std::move(b));
    }
    entry_ = leaderToBlock_[0];

    for (auto& b : blocks_) {
        if (b.end <= 0 || b.end - 1 >= n) continue;
        const Insn& ins = ir.insns[b.end - 1];
        const OpInfo& info = opInfo(ins.op);
        int fall = (b.end < n) ? leaderToBlock_[b.end] : -1;
        if (info.category == OpCategory::Return || info.category == OpCategory::Throw) {
            // no normal successors
        } else if (info.category == OpCategory::Branch) {
            if (ins.target >= 0 && ins.target < n) addEdge(b.id, leaderToBlock_[ins.target]);
            if (ins.op != Op::Goto && ins.op != Op::Goto16 && ins.op != Op::Goto32 && fall >= 0)
                addEdge(b.id, fall);
        } else if (info.category == OpCategory::Switch) {
            if (ins.dataIndex >= 0 && ins.dataIndex < static_cast<int>(ir.switches.size())) {
                for (int t : ir.switches[ins.dataIndex].targets) {
                    if (t >= 0 && t < n) addEdge(b.id, leaderToBlock_[t]);
                }
            }
            if (fall >= 0) addEdge(b.id, fall);
        } else if (fall >= 0) {
            addEdge(b.id, fall);
        }
    }

    for (const auto& tr : ir.tries) {
        if (tr.handler >= 0 && tr.handler < n) {
            auto it = leaderToBlock_.find(tr.handler);
            if (it != leaderToBlock_.end()) blocks_[it->second].isHandler = true;
        }
    }

    computeRPO();
    computeDominators();
    computePostDominators();
}

void CFG::computeRPO() {
    std::vector<bool> seen(blocks_.size(), false);
    std::vector<int> post;
    std::function<void(int)> dfs = [&](int u) {
        seen[u] = true;
        for (int v : blocks_[u].succ) if (!seen[v]) dfs(v);
        post.push_back(u);
    };
    dfs(entry_);
    rpo_.assign(post.rbegin(), post.rend());
    for (size_t i = 0; i < rpo_.size(); ++i) {
        blocks_[rpo_[i]].rpo = static_cast<int>(i);
        blocks_[rpo_[i]].isReachable = true;
    }
}

void CFG::computeDomFrom(const std::vector<std::vector<int>>& preds, int root,
                         const std::vector<int>& rank,
                         std::vector<int>& outDom, std::vector<int>& outIdom) {
    int n = static_cast<int>(preds.size());
    outDom.assign(n, -1);
    outIdom.assign(n, -1);
    outDom[root] = root;
    bool changed = true;
    while (changed) {
        changed = false;
        for (int b = 0; b < n; ++b) {
            if (b == root) continue;
            int newDom = -1;
            for (int p : preds[b]) {
                if (outDom[p] == -1) continue;
                if (newDom == -1) newDom = outDom[p];
                else {
                    // walk dominator chains to find common ancestor
                    int a = outDom[p], c = newDom;
                    while (a != c) {
                        if (outDom[a] == -1) { a = root; break; }
                        if (outDom[c] == -1) { c = root; break; }
                        if (rank[a] > rank[c]) a = outDom[a];
                        else c = outDom[c];
                    }
                    newDom = a;
                }
            }
            if (newDom != -1 && outDom[b] != newDom) {
                outDom[b] = newDom;
                changed = true;
            }
        }
    }
    for (int b = 0; b < n; ++b) {
        if (b == root || outDom[b] == -1) continue;
        outIdom[b] = outDom[b];
    }
}

void CFG::computeDominators() {
    int n = static_cast<int>(blocks_.size());
    std::vector<std::vector<int>> preds(n);
    for (int i = 0; i < n; ++i) {
        if (!blocks_[i].isReachable) continue;
        for (int p : blocks_[i].pred) if (blocks_[p].isReachable) preds[i].push_back(p);
    }
    std::vector<int> idom, rank(n, 0);
    for (int i = 0; i < n; ++i) rank[i] = blocks_[i].rpo;
    computeDomFrom(preds, entry_, rank, dom_, idom);
    for (auto& b : blocks_) b.domChildren.clear();
    for (int i = 0; i < n; ++i) {
        if (i == entry_ || dom_[i] < 0) continue;
        blocks_[dom_[i]].domChildren.push_back(i);
    }
}

void CFG::computePostDominators() {
    int n = static_cast<int>(blocks_.size());
    int vexit = n;
    std::vector<std::vector<int>> preds(n + 1); // predecessors in reversed graph = original succ
    for (int i = 0; i < n; ++i) {
        for (int s : blocks_[i].succ) preds[i].push_back(s);
        if (blocks_[i].succ.empty() || !blocks_[i].isReachable) preds[vexit].push_back(i);
    }
    std::vector<int> dom, idom, rank(n + 1, 0);
    for (int i = 0; i < n; ++i) rank[i] = n - blocks_[i].rpo;
    rank[vexit] = -1;
    computeDomFrom(preds, vexit, rank, dom, idom);
    ipdom_.assign(n, -1);
    for (int i = 0; i < n; ++i) {
        if (idom[i] != vexit) ipdom_[i] = idom[i];
        blocks_[i].ipdom = ipdom_[i];
    }
}

bool CFG::dominates(int a, int b) const {
    if (a < 0 || b < 0 || a >= static_cast<int>(dom_.size()) || b >= static_cast<int>(dom_.size())) return false;
    if (a == b) return true;
    int cur = b;
    for (int step = 0; step < 1000 && cur != -1; ++step) {
        if (cur == a) return true;
        cur = dom_[cur];
    }
    return false;
}

bool CFG::postDominates(int a, int b) const {
    if (a < 0 || b < 0 || a >= static_cast<int>(ipdom_.size()) || b >= static_cast<int>(ipdom_.size())) return false;
    if (a == b) return true;
    int cur = b;
    for (int step = 0; step < 1000 && cur != -1; ++step) {
        if (cur == a) return true;
        cur = ipdom_[cur];
    }
    return false;
}

int CFG::domIntersect(int b1, int b2) const {
    while (b1 != b2 && b1 >= 0 && b2 >= 0) {
        while (b1 >= 0 && b1 != b2 && blocks_[b1].rpo > blocks_[b2].rpo) b1 = dom_[b1];
        while (b2 >= 0 && b1 != b2 && blocks_[b2].rpo > blocks_[b1].rpo) b2 = dom_[b2];
    }
    return b1;
}

int CFG::postDomIntersect(int b1, int b2) const {
    if (b1 < 0) return b2;
    if (b2 < 0) return b1;
    std::set<int> anc;
    int cur = b1;
    for (int i = 0; i < 1000 && cur >= 0; ++i) {
        anc.insert(cur);
        cur = ipdom_[cur];
    }
    cur = b2;
    for (int i = 0; i < 1000 && cur >= 0; ++i) {
        if (anc.count(cur)) return cur;
        cur = ipdom_[cur];
    }
    return -1;
}

int CFG::commonPostDominator(const std::vector<int>& bs) const {
    int acc = -1;
    for (int b : bs) acc = postDomIntersect(acc, b);
    return acc;
}

int CFG::blockOfInsn(int idx) const {
    auto it = leaderToBlock_.upper_bound(idx);
    if (it == leaderToBlock_.begin()) return -1;
    --it;
    if (it->second >= static_cast<int>(blocks_.size())) return -1;
    if (idx >= blocks_[it->second].end) return -1;
    return it->second;
}

int CFG::leaderBlock(int idx) const {
    auto it = leaderToBlock_.find(idx);
    return it == leaderToBlock_.end() ? -1 : it->second;
}

}  // namespace s2j
