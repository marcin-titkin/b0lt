// SPDX-License-Identifier: MIT
/*
$info$
tags: ir|opts
desc: Conservative static Safe TSO Elision (Stack-Escape + RBP Frame + Read-Only .rdata)
$end_info$
*/

#include "Interface/IR/IR.h"
#include "Interface/IR/IREmitter.h"
#include "Interface/IR/PassManager.h"
#include "Interface/IR/Passes.h"
#include "Interface/IR/RegisterAllocationData.h"
#include "Interface/IR/Passes/SafeTsoElisionPass.h"

#include <FEXCore/Core/X86Enums.h>
#include <FEXCore/IR/IR.h>
#include <FEXCore/Utils/Profiler.h>
#include <FEXCore/fextl/vector.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace FEXCore::IR {

static_assert(sizeof(IROp_LoadMem) == sizeof(IROp_LoadMemTSO),
              "LoadMem and LoadMemTSO must have identical IR node layout");
static_assert(sizeof(IROp_StoreMem) == sizeof(IROp_StoreMemTSO),
              "StoreMem and StoreMemTSO must have identical IR node layout");
static_assert(offsetof(IROp_LoadMem, Addr) == offsetof(IROp_LoadMemTSO, Addr),
              "LoadMem/LoadMemTSO Addr offset mismatch");
static_assert(offsetof(IROp_StoreMem, Addr) == offsetof(IROp_StoreMemTSO, Addr),
              "StoreMem/StoreMemTSO Addr offset mismatch");

class SafeTsoElisionPass final : public FEXCore::IR::Pass {
public:
  SafeTsoElisionPass(fextl::vector<ReadOnlyRange> Ranges, SafeTsoElisionStats* StatsPtr)
    : RORanges(std::move(Ranges)), ExternalStats(StatsPtr) {}

  void Run(IREmitter* IREmit) override;

private:
  bool IsReadOnlyAddress(uint64_t Addr) const {
    for (const auto& R : RORanges) {
      if (Addr >= R.Start && Addr < R.End) {
        return true;
      }
    }
    return false;
  }

  fextl::vector<ReadOnlyRange> RORanges;
  SafeTsoElisionStats* ExternalStats {};
};

void SafeTsoElisionPass::Run(IREmitter* IREmit) {
  if (std::getenv("FEX_DISABLE_SAFE_TSO")) {
    return;
  }
  FEXCORE_PROFILE_SCOPED("PassManager::SafeTsoElision");

  auto CurrentIR = IREmit->ViewIR();
  const auto SSACount = CurrentIR.GetSSACount();
  if (SSACount == 0) {
    return;
  }

  const auto* HeaderOp = CurrentIR.GetHeader();
  const uint64_t EntryRIP = HeaderOp ? HeaderOp->OriginalRIP : 0;

  fextl::vector<uint8_t> IsStackDerived(SSACount, 0);
  fextl::vector<uint8_t> IsReadOnlyPtr(SSACount, 0);

  bool EntrySetsRbpFrame = false;
  bool RbpClobberedBeforeBranch = false;
  bool RbpLiveStack = false;
  bool FunctionStackEscaped = false;

  auto IsNodePhysicalReg = [&](OrderedNodeWrapper Wrapper, uint8_t TargetReg) -> bool {
    if (Wrapper.IsInvalid()) return false;
    if (Wrapper.IsImmediate()) {
      const PhysicalRegister Reg(Wrapper);
      return Reg.AsRegClass() == RegClass::GPRFixed && Reg.Reg == TargetReg;
    }
    if (Wrapper.ID().Value >= SSACount) return false;
    auto* Node = CurrentIR.GetNode(Wrapper);
    if (!Node) return false;
    const PhysicalRegister Reg(Node);
    return Reg.AsRegClass() == RegClass::GPRFixed && Reg.Reg == TargetReg;
  };

  auto SafeNodeStack = [&](OrderedNodeWrapper Wrapper) -> bool {
    if (Wrapper.IsInvalid()) return false;
    if (!Wrapper.IsImmediate()) {
      const auto ID = Wrapper.ID().Value;
      if (ID < SSACount && IsStackDerived[ID] != 0) return true;
    }
    if (IsNodePhysicalReg(Wrapper, X86State::REG_RSP)) return true;
    if (RbpLiveStack && IsNodePhysicalReg(Wrapper, X86State::REG_RBP)) return true;
    return false;
  };

  auto SafeNodeRO = [&](OrderedNodeWrapper Wrapper) -> bool {
    if (Wrapper.IsInvalid() || Wrapper.IsImmediate()) return false;
    const auto ID = Wrapper.ID().Value;
    return ID < SSACount && IsReadOnlyPtr[ID] != 0;
  };

  // Phase 1: Function-wide stack/RBP frame propagation & conservative escape detection.
  bool IsFirstBlock = true;
  for (auto [BlockNode, BlockHeader] : CurrentIR.GetBlocks()) {
    RbpLiveStack = IsFirstBlock ? false : EntrySetsRbpFrame;
    bool BlockClobberedRbp = false;

    for (auto [CodeNode, IROp] : CurrentIR.GetCode(BlockNode)) {
      const auto ID = CurrentIR.GetID(CodeNode).Value;
      const PhysicalRegister DstReg(CodeNode);

      switch (IROp->Op) {
      case OP_CONSTANT: {
        const auto* Op = IROp->C<IROp_Constant>();
        if (IsReadOnlyAddress(static_cast<uint64_t>(Op->Constant))) {
          IsReadOnlyPtr[ID] = 1;
        }
        break;
      }
      case OP_ENTRYPOINTOFFSET: {
        const auto* Op = IROp->C<IROp_EntrypointOffset>();
        const uint64_t Target = EntryRIP + static_cast<uint64_t>(Op->Offset);
        if (IsReadOnlyAddress(Target)) {
          IsReadOnlyPtr[ID] = 1;
        }
        break;
      }
      case OP_INLINEENTRYPOINTOFFSET: {
        const auto* Op = IROp->C<IROp_InlineEntrypointOffset>();
        const uint64_t Target = EntryRIP + static_cast<uint64_t>(Op->Offset);
        if (IsReadOnlyAddress(Target)) {
          IsReadOnlyPtr[ID] = 1;
        }
        break;
      }
      case OP_JUMP:
      case OP_CONDJUMP: {
        if (BlockClobberedRbp) {
          RbpClobberedBeforeBranch = true;
        }
        break;
      }
      case OP_LOADREGISTER: {
        const auto* Op = IROp->C<IROp_LoadRegister>();
        if (Op->Class == RegClass::GPR) {
          if (Op->Reg == X86State::REG_RSP) {
            IsStackDerived[ID] = 1;
          } else if (Op->Reg == X86State::REG_RBP && RbpLiveStack) {
            IsStackDerived[ID] = 1;
          }
        }
        break;
      }
      case OP_STOREREGISTER: {
        const auto* Op = IROp->C<IROp_StoreRegister>();
        const bool ValIsStack = SafeNodeStack(Op->Value);
        if (DstReg.AsRegClass() == RegClass::GPRFixed) {
          if (DstReg.Reg == X86State::REG_RBP) {
            RbpLiveStack = ValIsStack;
            if (IsFirstBlock && ValIsStack) {
              EntrySetsRbpFrame = true;
            } else if (!ValIsStack) {
              BlockClobberedRbp = true;
            }
          } else if (DstReg.Reg != X86State::REG_RSP && ValIsStack) {
            FunctionStackEscaped = true;
          }
        } else if (ValIsStack) {
          FunctionStackEscaped = true;
        }
        break;
      }
      case OP_COPY:
      case OP_RMWHANDLE: {
        if (SafeNodeStack(IROp->Args[0])) IsStackDerived[ID] = 1;
        if (SafeNodeRO(IROp->Args[0])) IsReadOnlyPtr[ID] = 1;
        break;
      }
      case OP_ADD:
      case OP_SUB:
      case OP_ADDWITHFLAGS:
      case OP_SUBWITHFLAGS: {
        if (IROp->Size == OpSize::i64Bit) {
          const bool A = SafeNodeStack(IROp->Args[0]);
          const bool B = SafeNodeStack(IROp->Args[1]);
          if (A != B) {
            IsStackDerived[ID] = 1;
          }
          if (SafeNodeRO(IROp->Args[0]) || SafeNodeRO(IROp->Args[1])) {
            IsReadOnlyPtr[ID] = 1;
          }
        }
        break;
      }
      case OP_STOREMEM:
      case OP_STOREMEMTSO: {
        const auto* Op = IROp->C<IROp_StoreMem>();
        if (SafeNodeStack(Op->Value)) {
          FunctionStackEscaped = true;
        }
        break;
      }
      case OP_STORECONTEXT: {
        const auto* Op = IROp->C<IROp_StoreContext>();
        if (SafeNodeStack(Op->Value)) {
          FunctionStackEscaped = true;
        }
        break;
      }
      case OP_ATOMICFETCHADD:
      case OP_ATOMICFETCHSUB:
      case OP_ATOMICFETCHAND:
      case OP_ATOMICFETCHCLR:
      case OP_ATOMICFETCHOR:
      case OP_ATOMICFETCHXOR:
      case OP_ATOMICFETCHNEG:
      case OP_ATOMICSWAP:
      case OP_CAS:
      case OP_CASPAIR: {
        const uint8_t NumArgs = GetArgs(IROp->Op);
        for (uint8_t i = 0; i < NumArgs; ++i) {
          if (SafeNodeStack(IROp->Args[i])) {
            FunctionStackEscaped = true;
          }
        }
        break;
      }
      default: break;
      }

      // Track SRA-bound destination registers (e.g. %31(R5) = Add R4, #0x50).
      // Only architectural x86-64 GPRs (0..15) can escape; Reg >= 16 are internal flag/scratch temps.
      if (IROp->Op != OP_STOREREGISTER && IROp->Op != OP_LOADREGISTER &&
          DstReg.AsRegClass() == RegClass::GPRFixed && DstReg.Reg < 16) {
        if (DstReg.Reg == X86State::REG_RBP) {
          RbpLiveStack = (IsStackDerived[ID] != 0);
          if (IsFirstBlock && RbpLiveStack) {
            EntrySetsRbpFrame = true;
          } else if (!RbpLiveStack) {
            BlockClobberedRbp = true;
          }
        } else if (DstReg.Reg != X86State::REG_RSP && IsStackDerived[ID] != 0) {
          FunctionStackEscaped = true;
        }
      }
    }
    IsFirstBlock = false;
  }

  SafeTsoElisionStats LocalStats {};
  if (FunctionStackEscaped) {
    LocalStats.BlocksWithStackEscape++;
  }

  // Phase 2: Elide TSO on proven-safe stack-local or read-only .rdata accesses.
  // Track RbpLiveStack instruction-by-instruction so any non-stack overwrite of RBP
  // immediately disables RBP-based elision.
  const bool FunctionWideRbpSafe = EntrySetsRbpFrame && !RbpClobberedBeforeBranch;
  IsFirstBlock = true;
  for (auto [BlockNode, BlockHeader] : CurrentIR.GetBlocks()) {
    RbpLiveStack = IsFirstBlock ? false : FunctionWideRbpSafe;
    for (auto [CodeNode, IROp] : CurrentIR.GetCode(BlockNode)) {
      const auto ID = CurrentIR.GetID(CodeNode).Value;
      const PhysicalRegister DstReg(CodeNode);

      if (IROp->Op == OP_STOREREGISTER) {
        if (DstReg.AsRegClass() == RegClass::GPRFixed && DstReg.Reg == X86State::REG_RBP) {
          const auto* Op = IROp->C<IROp_StoreRegister>();
          RbpLiveStack = SafeNodeStack(Op->Value);
        }
      } else if (IROp->Op != OP_LOADREGISTER &&
                 DstReg.AsRegClass() == RegClass::GPRFixed && DstReg.Reg == X86State::REG_RBP) {
        RbpLiveStack = (IsStackDerived[ID] != 0);
      } else if (IROp->Op == OP_LOADMEMTSO) {
        LocalStats.TotalTsoMemOps++;
        auto* Op = IROp->CW<IROp_LoadMemTSO>();
        if (!FunctionStackEscaped && SafeNodeStack(Op->Addr)) {
          Op->Header.Op = OP_LOADMEM;
          LocalStats.ElidedStackLoads++;
        } else if (SafeNodeRO(Op->Addr)) {
          Op->Header.Op = OP_LOADMEM;
          LocalStats.ElidedReadOnlyLoads++;
        } else {
          LocalStats.KeptSharedOrEscaped++;
        }
      } else if (IROp->Op == OP_STOREMEMTSO) {
        LocalStats.TotalTsoMemOps++;
        auto* Op = IROp->CW<IROp_StoreMemTSO>();
        if (!FunctionStackEscaped && SafeNodeStack(Op->Addr)) {
          Op->Header.Op = OP_STOREMEM;
          LocalStats.ElidedStackStores++;
        } else {
          LocalStats.KeptSharedOrEscaped++;
        }
      }
    }
    IsFirstBlock = false;
  }

  if (ExternalStats) {
    ExternalStats->TotalTsoMemOps += LocalStats.TotalTsoMemOps;
    ExternalStats->ElidedStackLoads += LocalStats.ElidedStackLoads;
    ExternalStats->ElidedStackStores += LocalStats.ElidedStackStores;
    ExternalStats->ElidedReadOnlyLoads += LocalStats.ElidedReadOnlyLoads;
    ExternalStats->KeptSharedOrEscaped += LocalStats.KeptSharedOrEscaped;
    ExternalStats->BlocksWithStackEscape += LocalStats.BlocksWithStackEscape;
  }
}

fextl::unique_ptr<Pass> CreateSafeTsoElisionPass(
    fextl::vector<ReadOnlyRange> ReadOnlyRanges,
    SafeTsoElisionStats* OutStats) {
  return fextl::make_unique<SafeTsoElisionPass>(std::move(ReadOnlyRanges), OutStats);
}

} // namespace FEXCore::IR
