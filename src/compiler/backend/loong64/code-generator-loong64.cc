// Copyright 2021 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// This file contains the loong64 code generator implementation.
// Ported from chromium-review.googlesource.com/c/v8/v8/+/7519464

#include "src/compiler/backend/loong64/code-generator-loong64.h"

namespace v8 {
namespace internal {
namespace compiler {

// ... earlier code generator methods ...

void CodeGenerator::AssembleReturn(InstructionOperand* additional_pop_count) {
  Loong64OperandConverter g(this, nullptr);
  
  if (frame_access_state()->has_frame() && 
      !frame_access_state()->frame()->WillDeoptimizeSelf()) {
    AssembleDeconstructFrame();
  } else if (frame_access_state()->has_frame()) {
    // Canonicalize JSFunction return sites for now unless they have an variable
    // number of stack slot pops.
    if (additional_pop_count->IsImmediate() &&
        g.ToConstant(additional_pop_count).ToInt32() == 0) {
      if (return_label_.is_bound()) {
        __ Branch(&return_label_);
        return;
      } else {
        __ bind(&return_label_);
      }
    }
    if (drop_jsargs) {
      // Get the actual argument count
      __ Ld_d(t0, MemOperand(fp, StandardFrameConstants::kArgCOffset));
    }
    AssembleDeconstructFrame();
  }
  if (drop_jsargs) {
    // We must pop all arguments from the stack (including the receiver). This
    // number of arguments is given by max(1 + argc_reg, parameter_count).
    if (parameter_slots > 1) {
      __ li(t1, parameter_slots);
      __ slt(t2, t0, t1);
      __ Movn(t0, t1, t2);
    }
    __ Alsl_d(sp, t0, sp, kSystemPointerSizeLog2);
  } else if (additional_pop_count->IsImmediate()) {
    int additional_count = g.ToConstant(additional_pop_count).ToInt32();
    __ Drop(parameter_slots + additional_count);
  } else {
    Register pop_reg = g.ToRegister(additional_pop_count);
    __ Drop(parameter_slots);
    __ Alsl_d(sp, pop_reg, sp, kSystemPointerSizeLog2);
  }
  __ Ret();
}

// NEW: Implementation of AssembleArchSelect for loong64
// This was previously UNIMPLEMENTED() and is now fully implemented
// to support conditional select operations.
//
// Port of commit 8337fb29479760d2bed57686dde3ca5df2952e2f
void CodeGenerator::AssembleArchSelect(Instruction* instr,
                                       FlagsCondition condition) {
  Loong64OperandConverter i(this, instr);
  // The result register is always the last output of the instruction.
  size_t output_index = instr->OutputCount() - 1;
  // We don't know how many inputs were consumed by the condition, so we have to
  // calculate the indices of the last two inputs.
  DCHECK_GE(instr->InputCount(), 4);
  size_t true_value_index = instr->InputCount() - 2;
  size_t false_value_index = instr->InputCount() - 1;

  if (instr->arch_opcode() == kLoong64Tst) {
    Condition cc = FlagsConditionToConditionTst(condition);
    Register result = i.OutputRegister(output_index);
    Register v_true = i.InputOrZeroRegister(true_value_index);
    Register v_false = i.InputOrZeroRegister(false_value_index);
    if (v_true == zero_reg || v_false == zero_reg) {
      if (v_true == zero_reg) {
        v_true = v_false;
        cc = NegateCondition(cc);
      }
      if (cc == eq)
        __ masknez(result, v_true, t8);
      else
        __ maskeqz(result, v_true, t8);
    } else if (result == v_true || result == v_false) {
      if (result == v_false) {
        v_false = v_true;
        cc = NegateCondition(cc);
      }
      Label done;
      __ Branch(&done, cc, t8, Operand(0));
      __ Move(result, v_false);
      __ bind(&done);
    } else {
      UseScratchRegisterScope temps(masm());
      Register scratch = temps.Acquire();
      if (cc == eq) {
        Register temp = v_true;
        v_true = v_false;
        v_false = temp;
      }
      __ maskeqz(scratch, v_true, t8);
      __ masknez(result, v_false, t8);
      __ or_(result, scratch, result);
    }
    UseScratchRegisterScope temps(masm());
    temps.Include(t8);
    return;
  } else if (instr->arch_opcode() == kLoong64Cmp64 ||
             instr->arch_opcode() == kLoong64Cmp32) {
    Condition cc = FlagsConditionToConditionCmp(condition);
    Register left = i.InputRegister(0);
    Operand right = i.InputOperand(1);
    Register result = i.OutputRegister(output_index);
    Register v_true = i.InputOrZeroRegister(true_value_index);
    Register v_false = i.InputOrZeroRegister(false_value_index);
    if (v_true == zero_reg || v_false == zero_reg) {
      if (v_true == zero_reg) {
        v_true = v_false;
        cc = NegateCondition(cc);
      }
      UseScratchRegisterScope temps(masm());
      Register scratch = temps.Acquire();
      __ CompareWord(cc, scratch, left, right);
      __ maskeqz(result, v_true, scratch);
      return;
    } else if (result == v_true || result == v_false) {
      if (result == v_false) {
        v_false = v_true;
        cc = NegateCondition(cc);
      }
      Label done;
      __ Branch(&done, cc, left, right);
      __ Move(result, v_false);
      __ bind(&done);
    } else {
      Label true_label, done;
      __ Branch(&true_label, cc, left, right);
      __ Move(result, v_false);
      __ Branch(&done);
      __ bind(&true_label);
      __ Move(result, v_true);
      __ bind(&done);
    }
    return;
  } else {
    PrintF("AssembleArchSelect Unimplemented arch_opcode is : %d\n",
           instr->arch_opcode());
    TRACE("UNIMPLEMENTED code_generator_loong64: %s at line %d\n", __FUNCTION__,
          __LINE__);
    UNIMPLEMENTED();
  }
}

void CodeGenerator::FinishCode() {}

void CodeGenerator::PrepareForDeoptimizationExits(
    ZoneDeque<DeoptimizationExit*>* exits) {}

AllocatedOperand CodeGenerator::Push(InstructionOperand* source) {
  auto rep = LocationOperand::cast(source)->representation();
  int new_slots = ElementSizeInPointers(rep);
  Loong64OperandConverter g(this, nullptr);
  int last_frame_slot_id =
      frame_access_state_->frame()->GetTotalFrameSlotCount() - 1;
  int sp_delta = frame_access_state_->sp_delta();
  int slot_id = last_frame_slot_id + sp_delta + new_slots;
  AllocatedOperand stack_slot(LocationOperand::STACK_SLOT, rep, slot_id);
  // ... implementation continues
  return stack_slot;
}

}  // namespace compiler
}  // namespace internal
}  // namespace v8
