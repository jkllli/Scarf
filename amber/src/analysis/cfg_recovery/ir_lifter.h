#ifndef AMBER_ANALYSIS_IR_LIFTER_H
#define AMBER_ANALYSIS_IR_LIFTER_H

#include "../../representation/program.h"
#include "../../representation/dominator_tree.h"
#include <unordered_set>
#include <queue>
#include <vector>
#include <stack>

template <>
struct std::hash<std::pair<int, amber::CFG::Vertex *>>
{
    auto operator()(const std::pair<int, amber::CFG::Vertex *> &p) const
        -> std::size_t
    {
        return amber::hash_combine(
            std::hash<int>{}(p.first),
            std::hash<std::size_t>{}(reinterpret_cast<std::size_t>(p.second)));
    }
};

namespace amber
{
class IRLifter
{
    // 1. generate cfg (intra-procedural)
    // 2. generate SSA
    // 3. reconstruct function's parameters
  public:
    IRLifter(Program &p) : _program(p) {}

  private:
    auto generate_basic_blocks(Function *func) -> std::pair<
        std::unordered_map<CFG::Vertex *, std::vector<MicroCFG::Vertex *>>,
        std::unordered_map<MicroCFG::Vertex *, CFG::Vertex *>>
    {
        std::unordered_map<CFG::Vertex *, std::vector<MicroCFG::Vertex *>>
            bb_map;
        std::unordered_set<MicroCFG::Vertex *> visited;
        bb_map.insert(std::make_pair(
            func->cfg_partition->entry(),
            std::vector<MicroCFG::Vertex *>({ func->micro_cfg.entry() })));
        bb_map.insert(std::make_pair(
            func->cfg_partition->exit(),
            std::vector<MicroCFG::Vertex *>({ func->micro_cfg.exit() })));
        visited.insert(func->micro_cfg.entry());
        visited.insert(func->micro_cfg.exit());
        // bfs
        std::queue<std::pair<CFG::Vertex *,
                             MicroCFG::Vertex *>>
            queue;  // bb, vertex
        // init
        for (const auto &succ : func->micro_cfg.succs(func->micro_cfg.entry()))
        {
            if (succ == func->micro_cfg.exit()) continue;
            CFG::Vertex *new_bb =
                func->cfg_partition->add_vertex(CFG::V_BasicBlock);
            bb_map.insert(std::make_pair(
                new_bb, std::vector<MicroCFG::Vertex *>({ succ })));
            queue.push(std::make_pair(new_bb, succ));
            visited.insert(succ);
        }
        while (!queue.empty())
        {
            auto p = queue.front();
            queue.pop();
            const MicroCode *terminator = p.second->micro_codes.back();
            for (const auto &succ : func->micro_cfg.succs(p.second))
            {
                if (succ == func->micro_cfg.exit()) continue;
                if (!visited.contains(succ))
                {
                    if (func->micro_cfg.succ_count(p.second) > 1
                        || func->micro_cfg.pred_count(succ) > 1
                        || terminator->op == MicroOp::BRANCH
                        || terminator->op == MicroOp::CALL
                        || terminator->op == MicroOp::TRAP
                        || terminator->op == MicroOp::CBRANCH)
                    {
                        // jump or jump target
                        CFG::Vertex *new_bb =
                            func->cfg_partition->add_vertex(CFG::V_BasicBlock);
                        bb_map.insert(std::make_pair(
                            new_bb, std::vector<MicroCFG::Vertex *>({ succ })));
                        queue.push(std::make_pair(new_bb, succ));
                    }
                    else
                    {
                        bb_map[p.first].push_back(succ);
                        queue.push(std::make_pair(p.first, succ));
                    }
                    visited.insert(succ);
                }
            }
        }
        std::unordered_map<MicroCFG::Vertex *, CFG::Vertex *> rev_bb_map;
        for (const auto &v : bb_map)
        {
            for (const auto &m_v : v.second)
                rev_bb_map.insert(std::make_pair(m_v, v.first));
        }
        return std::make_pair(bb_map, rev_bb_map);
    }
    auto link_basic_blocks(
        Function *func,
        const std::unordered_map<CFG::Vertex *, std::vector<MicroCFG::Vertex *>>
            &bb_map,
        const std::unordered_map<MicroCFG::Vertex *, CFG::Vertex *> &rev_bb_map)
    {
        for (const auto &bb : bb_map)
        {
            auto micro_v = bb.second.back();
            auto bb_v    = bb.first;
            if (micro_v->micro_codes.size() > 0
                && (micro_v->micro_codes.back()->op == MicroOp::CALL
                    || micro_v->micro_codes.back()->op == MicroOp::TRAP))
            {
                // a call should only has at most 1 call-to-return edge in micro cfg
                CFG::Vertex *call =
                    func->cfg_partition->add_vertex(CFG::V_Call);
                _program.cfg.link(bb_v, call, CFG::E_Trivial);
                if (func->micro_cfg.succ_count(micro_v) > 1)
                    throw RuntimeError("bad call");
                else if (func->micro_cfg.succ_count(micro_v) == 1)
                {
                    CFG::Vertex *ret =
                        func->cfg_partition->add_vertex(CFG::V_CallReturn);
                    _program.cfg.link(call, ret, CFG::E_CallToReturn);
                    bb_v = ret;
                }
            }
            for (const auto &succ : func->micro_cfg.succs(micro_v))
            {
                // note that the edge label is compatible
                auto lb = func->micro_cfg.edge_label(micro_v, succ);
                if ((lb & MicroCFG::E_TypeMask) == MicroCFG::E_CallToReturn)
                    lb = CFG::E_Trivial;
                _program.cfg.link(bb_v, rev_bb_map.at(succ), lb);
            }
        }
    }
    // IR traversal
    template <typename _UseH, typename _DefH>
    auto traverse_hir(CFG::Vertex *x, _UseH &&use_handler, _DefH &&def_handler)
    {
        for (const auto &c : x->codes())
        {
            for (auto &a : c->inputs) use_handler(a, c);
            for (auto &r : c->outputs) def_handler(r, c);
        }
    }
    // lift to high-level IR, generate basic blocks, ir codes
    auto lift_abstract_location(const AbstractLocation *loc)
        -> VersionedAbstractLocation
    {
        return VersionedAbstractLocation(0, loc);
    }
    auto generate_unary_ios(MicroCode *code,
                            std::vector<VersionedAbstractLocation> &ins,
                            std::vector<VersionedAbstractLocation> &outs)
    {
        ins.push_back(lift_abstract_location(code->operands[1]));
        outs.push_back(lift_abstract_location(code->operands[0]));
    }
    auto generate_binary_ios(MicroCode *code,
                             std::vector<VersionedAbstractLocation> &ins,
                             std::vector<VersionedAbstractLocation> &outs)
    {
        outs.push_back(lift_abstract_location(code->operands[0]));
        ins.push_back(lift_abstract_location(code->operands[1]));
        ins.push_back(lift_abstract_location(code->operands[2]));
    }
    auto generate_ir_code(Function *func, CFG::Vertex *block, MicroCode *code)
        -> void
    {
        std::vector<VersionedAbstractLocation> ins;
        std::vector<VersionedAbstractLocation> outs;
        switch (code->op)
        {
        case MicroOp::META:
            block->add_back_code(code, IROp::MACHINE, ins, outs);
            break;
        case MicroOp::NOP: break;
        case MicroOp::G_COPY:
            generate_unary_ios(code, ins, outs);
            block->add_back_code(code, IROp::ASSIGN, ins, outs);
            break;
        case MicroOp::G_LOAD:
            ins.push_back(lift_abstract_location(code->operands[1]));
            outs.push_back(lift_abstract_location(code->operands[0]));
            block->add_back_code(code, IROp::LOAD, ins, outs);
            break;
        case MicroOp::G_STORE:
            ins.push_back(lift_abstract_location(code->operands[1]));
            ins.push_back(lift_abstract_location(code->operands[0]));
            block->add_back_code(code, IROp::STORE, ins, outs);
            break;
        case MicroOp::BRANCH: {
            if (_program.cfg.linked(block, func->cfg_partition->exit()))
            {
                // a return branch
                for (const auto &r : func->return_values)
                    ins.push_back(lift_abstract_location(r));
                block->add_back_code(code, IROp::RET, ins, outs);
            }
            else
            {
                ins.push_back(lift_abstract_location(code->operands[0]));
                block->add_back_code(code, IROp::GOTO, ins, outs);
            }
            break;
        }
        case MicroOp::CBRANCH:
            ins.push_back(lift_abstract_location(code->operands[0]));
            ins.push_back(lift_abstract_location(code->operands[1]));
            ins.push_back(lift_abstract_location(code->operands[2]));
            block->add_back_code(code, IROp::CONDGOTO, ins, outs);
            break;
        case MicroOp::CALL: {
            ins.push_back(lift_abstract_location(code->operands[0]));
            std::unordered_set<const AbstractLocation *> parameters;
            std::unordered_set<const AbstractLocation *> return_values;
            for (const auto &callee : _program.call_graph.callees(code))
            {
                parameters.insert(callee->parameters.begin(),
                                  callee->parameters.end());
                return_values.insert(callee->return_values.begin(),
                                     callee->return_values.end());
            }
            for (const auto &param : parameters)
            {
                ins.push_back(lift_abstract_location(param));
            }
            for (const auto &retv : return_values)
            {
                outs.push_back(lift_abstract_location(retv));
            }
            block->add_back_code(code, IROp::CALL, ins, outs);
            break;
        }
        case MicroOp::TRAP:
            ins.push_back(lift_abstract_location(code->operands[0]));
            block->add_back_code(code, IROp::TRAP, ins, outs);
            break;
        case MicroOp::G_EQUAL:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::EQ, ins, outs);
            break;
        case MicroOp::G_NEQUAL:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::NEQ, ins, outs);
            break;
        case MicroOp::INT_SLESS:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::ISLT, ins, outs);
            break;
        case MicroOp::INT_LESS:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::ILT, ins, outs);
            break;
        case MicroOp::INT_SLESSEQUAL:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::ISLEQ, ins, outs);
            break;
        case MicroOp::INT_LESSEQUAL:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::ILEQ, ins, outs);
            break;
        case MicroOp::INT_ADD:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::IADD, ins, outs);
            break;
        case MicroOp::INT_SUB:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::ISUB, ins, outs);
            break;
        case MicroOp::INT_CARRY:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::ICARRY, ins, outs);
            break;
        case MicroOp::INT_ADDOVERFLOW:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::IADDOV, ins, outs);
            break;
        case MicroOp::INT_SUBOVERFLOW:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::ISUBOV, ins, outs);
            break;
        case MicroOp::INT_MUL:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::IMUL, ins, outs);
            break;
        case MicroOp::INT_DIV:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::IUDIV, ins, outs);
            break;
        case MicroOp::INT_SDIV:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::ISDIV, ins, outs);
            break;
        case MicroOp::INT_REM:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::IUREM, ins, outs);
            break;
        case MicroOp::INT_SREM:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::ISREM, ins, outs);
            break;
        case MicroOp::INT_NEG:
            generate_unary_ios(code, ins, outs);
            block->add_back_code(code, IROp::INEG, ins, outs);
            break;
        case MicroOp::INT_ZEXT:
            generate_unary_ios(code, ins, outs);
            block->add_back_code(code, IROp::IZEXT, ins, outs);
            break;
        case MicroOp::INT_SEXT:
            generate_unary_ios(code, ins, outs);
            block->add_back_code(code, IROp::ISEXT, ins, outs);
            break;
        case MicroOp::G_NEG:
            generate_unary_ios(code, ins, outs);
            block->add_back_code(code, IROp::NOT, ins, outs);
            break;
        case MicroOp::G_AND:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::AND, ins, outs);
            break;
        case MicroOp::G_OR:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::OR, ins, outs);
            break;
        case MicroOp::G_XOR:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::XOR, ins, outs);
            break;
        case MicroOp::G_LSL:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::LSL, ins, outs);
            break;
        case MicroOp::G_LSR:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::LSR, ins, outs);
            break;
        case MicroOp::G_ASR:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::ASR, ins, outs);
            break;
        case MicroOp::G_CONCAT:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::CONCAT, ins, outs);
            break;
        case MicroOp::G_SUBPART: {
            outs.push_back(lift_abstract_location(code->operands[0]));
            ins.push_back(lift_abstract_location(code->operands[1]));
            ins.push_back(lift_abstract_location(code->operands[2]));
            ins.push_back(lift_abstract_location(code->operands[3]));
            block->add_back_code(code, IROp::SUBPART, ins, outs);
            break;
        }
        case MicroOp::BOOL_NOT:
            generate_unary_ios(code, ins, outs);
            block->add_back_code(code, IROp::BNOT, ins, outs);
            break;
        case MicroOp::BOOL_AND:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::BAND, ins, outs);
            break;
        case MicroOp::BOOL_OR:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::BOR, ins, outs);
            break;
        case MicroOp::BOOL_XOR:
            generate_binary_ios(code, ins, outs);
            block->add_back_code(code, IROp::BXOR, ins, outs);
            break;
        default: throw RuntimeError("undefined micro code"); break;
        }
    }
    auto lift_ir(Function *func) -> void
    {
        CFG::Partition *part = func->cfg_partition;
        CFG &cfg             = _program.cfg;
        cfg.clear(part);
        std::unordered_map<CFG::Vertex *, std::vector<MicroCFG::Vertex *>>
            bb_map;
        std::unordered_map<MicroCFG::Vertex *, CFG::Vertex *> rev_bb_map;
        std::tie(bb_map, rev_bb_map) = generate_basic_blocks(func);
        link_basic_blocks(func, bb_map, rev_bb_map);
        // lift to high-level IR
        for (const auto &v : bb_map)
        {
            for (const auto &m_v : v.second)
            {
                CFG::Vertex *c_v = rev_bb_map[m_v];
                for (const auto &c : m_v->micro_codes)
                {
                    generate_ir_code(func, c_v, c);
                }
            }
        }
    }
    // generate SSA
    struct SreedharGao
    {
        std::unordered_map<CFG::Vertex *,
                           std::unordered_set<std::pair<int, CFG::Vertex *>>>
            dj_graph;  // 0 as D-edge, 1 as J-edge
        std::size_t num_level;
        std::unordered_map<CFG::Vertex *, std::size_t> level;
    };
    struct SreedharGaoContext
    {
        struct PiggyBank
        {
            CFG::Vertex *node;
            PiggyBank *next;
        };
        std::vector<std::unique_ptr<PiggyBank>> pb_pool;
        std::unordered_set<CFG::Vertex *> visited;
        std::unordered_set<CFG::Vertex *> inphi;
        std::unordered_set<CFG::Vertex *> alpha;
        std::vector<PiggyBank *> piggy_banks;
        std::size_t current_level;
        CFG::Vertex *current_root;
        std::unordered_set<CFG::Vertex *> IDF;
    };
    auto calc_dj_graph(Function *func,
                       const CFGPartitionDomTree &dom_tree,
                       SreedharGao &sg) -> void
    {
        // construct d-edges
        for (const auto &v : func->cfg_partition->vertices())
        {
            sg.dj_graph.insert(std::make_pair(
                v, std::unordered_set<std::pair<int, CFG::Vertex *>>()));
        }
        for (const auto &e : dom_tree.succs())
        {
            for (const auto &u : e.second)
                sg.dj_graph[e.first].insert(std::make_pair(0, u));
        }
        // construct j-edges
        for (const auto &x : func->cfg_partition->vertices())
        {
            for (const auto &y : _program.cfg.succs(x))
            {
                if (!dom_tree.sdom(x, y))
                    sg.dj_graph[x].insert(std::make_pair(1, y));
            }
        }
        // bfs, calc levels
        std::queue<CFG::Vertex *> queue;
        std::size_t cur_level = 0;
        std::size_t count     = 1;
        std::unordered_set<CFG::Vertex *> visited;
        queue.push(func->cfg_partition->entry());
        visited.insert(func->cfg_partition->entry());
        while (!queue.empty())
        {
            std::size_t new_count = 0;
            for (std::size_t i = 0; i < count; ++i)
            {
                CFG::Vertex *v = queue.front();
                queue.pop();
                sg.level[v] = cur_level;
                for (const auto &u : dom_tree.succs(v))
                {
                    if (!visited.contains(u))
                    {
                        new_count += 1;
                        queue.push(u);
                        visited.insert(u);
                    }
                }
            }
            count = new_count;
            cur_level += 1;
        }
        sg.num_level = cur_level;
    }
    auto sreedhar_gao_visit(SreedharGao &sg,
                            SreedharGaoContext &ctx,
                            CFG::Vertex *x) -> void
    {
        for (const auto &succ : sg.dj_graph[x])
        {
            auto y = succ.second;
            if (succ.first == 1)
            {
                // j edge
                if (sg.level[y] <= sg.level[ctx.current_root])
                {
                    if (!ctx.inphi.contains(y))
                    {
                        ctx.inphi.insert(y);
                        ctx.IDF.insert(y);
                        if (!ctx.alpha.contains(y))
                            sreedhar_gao_insert_node(sg, ctx, y);
                    }
                }
            }
            else
            {
                // d edge
                if (!ctx.visited.contains(y))
                {
                    ctx.visited.insert(y);
                    sreedhar_gao_visit(sg, ctx, y);
                }
            }
        }
    }
    auto sreedhar_gao_insert_node(SreedharGao &sg,
                                  SreedharGaoContext &ctx,
                                  CFG::Vertex *x) -> void
    {
        ctx.pb_pool.push_back(
            std::make_unique<SreedharGaoContext::PiggyBank>());
        auto pb                      = ctx.pb_pool.back().get();
        pb->node                     = x;
        pb->next                     = ctx.piggy_banks[sg.level[x]];
        ctx.piggy_banks[sg.level[x]] = pb;
    }
    auto sreedhar_gao_get_node(SreedharGao &sg, SreedharGaoContext &ctx)
        -> CFG::Vertex *
    {
        if (ctx.piggy_banks[ctx.current_level] != nullptr)
        {
            CFG::Vertex *x = ctx.piggy_banks[ctx.current_level]->node;
            ctx.piggy_banks[ctx.current_level] =
                ctx.piggy_banks[ctx.current_level]->next;
            return x;
        }
        for (std::size_t i = ctx.current_level; i >= 1; --i)
        {
            if (ctx.piggy_banks[i] != nullptr)
            {
                ctx.current_level  = i;
                CFG::Vertex *x     = ctx.piggy_banks[i]->node;
                ctx.piggy_banks[i] = ctx.piggy_banks[i]->next;
                return x;
            }
        }
        return nullptr;
    }
    auto calc_idf(SreedharGao &sg,
                  const std::unordered_set<CFG::Vertex *> &alpha)
        -> std::unordered_set<CFG::Vertex *>
    {
        SreedharGaoContext ctx;
        ctx.current_level = sg.num_level - 1;
        ctx.piggy_banks.resize(sg.num_level, nullptr);
        for (const auto &x : alpha)
        {
            ctx.alpha.insert(x);
            sreedhar_gao_insert_node(sg, ctx, x);
        }
        CFG::Vertex *x;
        while ((x = sreedhar_gao_get_node(sg, ctx)) != nullptr)
        {
            ctx.current_root = x;
            ctx.visited.insert(x);
            sreedhar_gao_visit(sg, ctx, x);
        }
        return ctx.IDF;
    }
    auto insert_phi(Function *func, const CFGPartitionDomTree &dom_tree) -> void
    {
        // Sreedhar-Gao algorithm
        // https://dl.acm.org/doi/pdf/10.1145/199448.199464

        // first, get definition sites
        std::unordered_map<VersionedAbstractLocation,
                           std::unordered_set<CFG::Vertex *>>
            defs;
        for (const auto &v : func->cfg_partition->vertices())
        {
            traverse_hir(
                v,
                [](const VersionedAbstractLocation &, IRCode *) -> void {},
                [&defs, v](const VersionedAbstractLocation &var,
                           IRCode *) -> void {
                    if (defs.contains(var))
                        defs[var].insert(v);
                    else
                    {
                        defs.insert(std::make_pair(
                            var, std::unordered_set<CFG::Vertex *>({ v })));
                    }
                });
        }

        // calc DJ Graph
        SreedharGao sg;
        calc_dj_graph(func, dom_tree, sg);
        // calc IDF and insert phis
        for (const auto &def : defs)
        {
            auto IDF = calc_idf(sg, def.second);
            for (const auto &v : IDF)
            {
                auto count                     = _program.cfg.pred_count(v);
                VersionedAbstractLocation aloc = def.first;
                v->add_front_code(
                    nullptr,
                    IROp::PHI,
                    std::vector<VersionedAbstractLocation>(count, aloc),
                    std::vector<VersionedAbstractLocation>(1, aloc));
            }
        }
    }
    struct RenameContext
    {
        std::unordered_map<AbstractLocation *, std::stack<std::size_t>> stack;
        std::unordered_map<AbstractLocation *, std::size_t> count;
    };
    auto rename_block(Function *func,
                      const CFGPartitionDomTree &dom_tree,
                      RenameContext &ctx,
                      CFG::Vertex *x) -> void
    {
        // rename the instructions in this block
        traverse_hir(
            x,
            [&](const VersionedAbstractLocation &var, IRCode *c) -> void {
                if (var.location->space != AbstractAddressSpace::Constant
                    && c->op != IROp::PHI)
                {
                    const_cast<std::size_t &>(var.version) =
                        ctx.stack[const_cast<AbstractLocation *>(var.location)]
                            .top();
                }
            },
            [&](const VersionedAbstractLocation &var, IRCode *) -> void {
                ctx.count[const_cast<AbstractLocation *>(var.location)] += 1;
                ctx.stack[const_cast<AbstractLocation *>(var.location)].push(
                    ctx.count[const_cast<AbstractLocation *>(var.location)]);
                const_cast<std::size_t &>(var.version) =
                    ctx.stack[const_cast<AbstractLocation *>(var.location)]
                        .top();
            });
        // rename phi in successors
        for (const auto &y : _program.cfg.succs(x))
        {
            // get the right position of this successor
            std::size_t pred_idx = 0;
            for (const auto &pred : _program.cfg.preds(y))
            {
                if (pred == x) break;
                ++pred_idx;
            }
            for (const auto &c : y->codes())
            {
                if (c->op == IROp::PHI)
                {
                    const_cast<std::size_t &>(c->inputs[pred_idx].version) =
                        ctx.stack[const_cast<AbstractLocation *>(
                                      c->outputs[0].location)]
                            .top();
                }
                else
                    break;  // phis are all at the beginning
            }
        }

        // traverse successors of dominator tree
        for (const auto &y : dom_tree.succs(x))
        {
            rename_block(func, dom_tree, ctx, y);
        }
        // popup
        traverse_hir(
            x,
            [](const VersionedAbstractLocation &, IRCode *) -> void {},
            [&](const VersionedAbstractLocation &var, IRCode *) -> void {
                ctx.stack[const_cast<AbstractLocation *>(var.location)].pop();
            });
    }
    auto rename(Function *func, const CFGPartitionDomTree &dom_tree) -> void
    {
        // global renaming
        RenameContext ctx;
        for (const auto &aloc : _program.aloc_pool.locations())
        {
            ctx.count.insert(
                std::make_pair(const_cast<AbstractLocation *>(aloc), 0));
            ctx.stack.insert(
                std::make_pair(const_cast<AbstractLocation *>(aloc),
                               std::stack<std::uint64_t>()));
            ctx.stack[const_cast<AbstractLocation *>(aloc)].push(0);
        }
        rename_block(func, dom_tree, ctx, func->cfg_partition->entry());
    }
    auto to_ssa(Function *func) -> CFGPartitionDomTree
    {
        CFGPartitionDomTree dom_tree;
        dom_tree.generate(*func);
        insert_phi(func, dom_tree);
        rename(func, dom_tree);
        return dom_tree;
    }
    // postprocess
    auto normalize_phi(Function *func) -> void
    {
        for (const auto &bb_v : func->cfg_partition->vertices())
        {
            for (const auto &c : bb_v->codes())
            {
                if (c->op != IROp::PHI) continue;  // phis are always at front
                std::unordered_set<VersionedAbstractLocation> alocs;
                for (const auto &i : c->inputs) alocs.insert(i);
                const_cast<std::vector<VersionedAbstractLocation> &>(c->inputs)
                    .clear();
                for (const auto &v : alocs)
                    const_cast<std::vector<VersionedAbstractLocation> &>(
                        c->inputs)
                        .push_back(v);
            }
        }
    }
    auto collect_def_use(Function *func)
    {
        std::unordered_map<VersionedAbstractLocation, IRCode *> defs;
        std::unordered_map<VersionedAbstractLocation,
                           std::unordered_set<IRCode *>>
            uses;
        for (const auto &bb_v : func->cfg_partition->vertices())
        {
            traverse_hir(
                bb_v,
                [&](const VersionedAbstractLocation &var,
                    IRCode *code) -> void {
                    if (var.location->space == AbstractAddressSpace::Constant)
                        return;
                    auto it = uses.find(var);
                    if (it != uses.end())
                        it->second.insert(code);
                    else
                    {
                        uses.insert(std::make_pair(
                            var, std::unordered_set<IRCode *>({ code })));
                    }
                },
                [&](const VersionedAbstractLocation &var,
                    IRCode *code) -> void {
                    if (defs.contains(var)) throw RuntimeError("bad ir");
                    defs.insert(std::make_pair(var, code));
                });
        }
        return std::make_pair(defs, uses);
    }
    auto eliminate_dead_code(
        Function *func,
        std::unordered_map<VersionedAbstractLocation, IRCode *> &defs,
        std::unordered_map<VersionedAbstractLocation,
                           std::unordered_set<IRCode *>> &uses) -> void
    {
        auto remove_use = [&](const VersionedAbstractLocation &var,
                              IRCode *code) {
            if (var.location->space == AbstractAddressSpace::Constant) return;
            uses[var].erase(code);
            if (uses[var].empty()) uses.erase(var);
        };
        std::unordered_set<IRCode *> dead_codes;
        std::queue<VersionedAbstractLocation> worklist;
        do
        {
            while (!worklist.empty())
            {
                auto dead_def = worklist.front();
                worklist.pop();
                defs.erase(dead_def);
            }
            for (const auto &def : defs)
            {
                if (!uses.contains(def.first))
                {
                    IRCode *c = def.second;
                    // we need to reject all uses in dead code
                    if (c->op == IROp::CALL)
                    {
                        ;  // ignore
                    }
                    else
                    {
                        dead_codes.insert(def.second);
                        worklist.push(def.first);
                        for (const auto &a : c->inputs)
                        {
                            remove_use(a, c);
                        }
                    }
                }
            }
        } while (!worklist.empty());
        // remove dead codes
        for (const auto &v : func->cfg_partition->vertices())
        {
            v->remove_codes([&dead_codes](IRCode *c) -> bool {
                return dead_codes.contains(c);
            });
        }
    }
    auto recover_parameters(
        Function *func,
        const std::unordered_map<VersionedAbstractLocation,
                                 std::unordered_set<IRCode *>> &uses) -> void
    {
        const_cast<std::remove_cvref_t<decltype(func->parameters)> &>(
            func->parameters)
            .clear();
        for (const auto &use : uses)
        {
            if (use.first.location->space == AbstractAddressSpace::Register
                && use.first.version == 0)
            {
                std::size_t valid_use = 0;
                for (const auto &c : use.second)
                {
                    if (c->op != IROp::RET) valid_use += 1;
                }
                if (valid_use > 0)
                    const_cast<
                        std::remove_cvref_t<decltype(func->parameters)> &>(
                        func->parameters)
                        .insert(use.first.location);
            }
        }
    }

  public:
    auto postprocess(Function *func) -> void
    {
        normalize_phi(func);
        std::unordered_map<VersionedAbstractLocation, IRCode *> defs;
        std::unordered_map<VersionedAbstractLocation,
                           std::unordered_set<IRCode *>>
            uses;
        std::tie(defs, uses) = collect_def_use(func);
        recover_parameters(func, uses);
        eliminate_dead_code(func, defs, uses);
    }
    auto lift(Function *func)
    {
        lift_ir(func);
        auto dom_tree = to_ssa(func);
        postprocess(func);
        return dom_tree;
    }

  private:
    Program &_program;
};
}  // namespace amber
#endif