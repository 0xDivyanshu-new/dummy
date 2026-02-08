// Copyright 2021 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// This file contains the loong64 instruction selector implementation.
// Ported from chromium-review.googlesource.com/c/v8/v8/+/7519464

#include "src/compiler/backend/loong64/instruction-selector-loong64.h"

namespace v8 {
namespace internal {
namespace compiler {

// ... earlier instruction selector methods ...

// UPDATED: VisitWordCompare now handles conditional select operations
// The key changes:
// 1. Build inputs array that includes true/false values for select operations
// 2. Pass input_count to EmitWithContinuation instead of using arraysize(inputs)
// 3. Support IsSelect() continuation type
void InstructionSelector::VisitWordCompare(InstructionCode opcode,
                                 InstructionOperand left,
                                 InstructionOperand right,
                                 FlagsContinuation* cont) {
  Loong64OperandGenerator g(this);
  InstructionOperand inputs[4];
  size_t input_count = 0;
  inputs[input_count++] = left;
  inputs[input_count++] = right;
  if (cont->IsSelect()) {
    inputs[input_count++] = g.UseRegisterOrImmediateZero(cont->true_value());
    inputs[input_count++] = g.UseRegisterOrImmediateZero(cont->false_value());
  }
#ifdef V8_COMPRESS_POINTERS
  if (opcode == kLoong64Cmp32) {
    if (right.IsImmediate()) {
      InstructionOperand temps[1] = {g.TempRegister()};
      return EmitWithContinuation(opcode, 0, nullptr, input_count,
                                  inputs, arraysize(temps), temps,
                                  cont);
    } else {
      InstructionOperand temps[2] = {g.TempRegister(), g.TempRegister()};
      return EmitWithContinuation(opcode, 0, nullptr, input_count,
                                  inputs, arraysize(temps), temps,
                                  cont);
    }
  }
#endif
  return EmitWithContinuation(opcode, 0, nullptr, input_count, inputs,
                              cont);
}

// Shared routine for multiple float32 compare operations.
void InstructionSelector::VisitFloat32Compare(Node* node,
                                              FlagsContinuation* cont) {
  // ... implementation
}

// ... more instruction selector methods ...

// NEW: AddOutputToSelectContinuation implementation
// Previously this was UNREACHABLE(), now properly adds output register
// for select continuation operations.
void InstructionSelector::AddOutputToSelectContinuation(OperandGenerator* g,
                                                        int first_input_index,
                                                        OpIndex node) {
  continuation_outputs_.push_back(g->DefineAsRegister(node));
}

// UPDATED: SupportedMachineOperatorFlags now includes kWord64Select
// This enables the backend to handle 64-bit conditional select operations.
// static
MachineOperatorBuilder::Flags
InstructionSelector::SupportedMachineOperatorFlags() {
  return MachineOperatorBuilder::kFloat64RoundDown |
         MachineOperatorBuilder::kFloat32RoundDown |
         MachineOperatorBuilder::kFloat64RoundUp |
         MachineOperatorBuilder::kFloat32RoundUp |
         MachineOperatorBuilder::kFloat64RoundTruncate |
         MachineOperatorBuilder::kFloat32RoundTruncate |
         MachineOperatorBuilder::kFloat64RoundTiesEven |
         MachineOperatorBuilder::kFloat32RoundTiesEven |
         MachineOperatorBuilder::kWord64Select;  // NEW: Added Word64Select support
}

// static
MachineOperatorBuilder::AlignmentRequirements
InstructionSelector::AlignmentRequirements() {
  return MachineOperatorBuilder::AlignmentRequirements::
      FullUnalignedAccessSupport();
}

}  // namespace compiler
}  // namespace internal
}  // namespace v8
