#pragma once

#include <map>
#include <string>
#include <vector>

#include "s2j/ir.hpp"

namespace s2j {

struct Block {
    int id = -1;
    int begin = 0;  // inclusive instruction index
    int end = 0;    // exclusive instruction index
    std::vector<int> succ;
    std::vector<int> pred;
    bool isHandler = false;
    bool isReachable = false;
    int dom = -1;
    std::vector<int> domChildren;
    int ipdom = -1;
    int rpo = 0;
};

class CFG {
public:
    static constexpr int VIRTUAL_EXIT = -2;

    void build(const MethodIR& ir);
    void computeDominators();
    void computePostDominators();

    bool dominates(int a, int b) const;
    bool postDominates(int a, int b) const;
    int domIntersect(int a, int b) const;
    int postDomIntersect(int a, int b) const;
    int commonPostDominator(const std::vector<int>& blocks) const;

    const std::vector<Block>& blocks() const { return blocks_; }
    const Block& block(int id) const { return blocks_[id]; }
    int size() const { return static_cast<int>(blocks_.size()); }
    int ipdom(int b) const { return (b >= 0 && b < static_cast<int>(ipdom_.size())) ? ipdom_[b] : -1; }
    int entry() const { return entry_; }
    int blockOfInsn(int idx) const;
    int leaderBlock(int idx) const;
    const std::vector<int>& rpo() const { return rpo_; }
    bool isHandler(int blockId) const {
        return blockId >= 0 && blockId < static_cast<int>(blocks_.size()) && blocks_[blockId].isHandler;
    }

private:
    void addEdge(int from, int to);
    void computeRPO();
    void computeDomFrom(const std::vector<std::vector<int>>& preds, int root,
                        const std::vector<int>& rank,
                        std::vector<int>& outDom, std::vector<int>& outIdom);

    std::vector<Block> blocks_;
    std::map<int, int> leaderToBlock_;
    std::vector<int> rpo_;
    int entry_ = 0;
    std::vector<int> dom_;
    std::vector<int> ipdom_;
};

}  // namespace s2j
