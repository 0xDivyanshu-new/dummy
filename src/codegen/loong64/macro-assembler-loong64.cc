// Copyright 2021 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// This file contains the loong64 macro assembler implementation.
// Ported from chromium-review.googlesource.com/c/v8/v8/+/7519464

#include "src/codegen/loong64/macro-assembler-loong64.h"

namespace v8 {
namespace internal {

void MacroAssembler::MaybeSaveRegisters(RegList registers) {
  if (registers.is_empty()) return;
  MultiPush(registers);
}

void MacroAssembler::MaybeRestoreRegisters(RegList registers) {
  if (registers.is_empty()) return;
  MultiPop(registers);
}

void MacroAssembler::CallEphemeronKeyBarrier(Register object, Operand offset,
                                             SaveFPRegsMode fp_mode) {
  ASM_CODE_COMMENT(this);
  RegList registers = WriteBarrierDescriptor::ComputeSavedRegisters(object);
  MaybeSaveRegisters(registers);

  Register object_parameter = WriteBarrierDescriptor::ObjectRegister();
  Register slot_address_parameter =
      WriteBarrierDescriptor::SlotAddressRegister();

  MoveObjectAndSlot(object_parameter, slot_address_parameter, object, offset);

  CallBuiltin(Builtins::EphemeronKeyBarrier(fp_mode));
  MaybeRestoreRegisters(registers);
}

void MacroAssembler::CallIndirectPointerBarrier(Register object, Operand offset,
                                                SaveFPRegsMode fp_mode,
                                                IndirectPointerTag tag) {
  ASM_CODE_COMMENT(this);
  RegList registers =
      IndirectPointerWriteBarrierDescriptor::ComputeSavedRegisters(object);
  MaybeSaveRegisters(registers);

  MoveObjectAndSlot(
      IndirectPointerWriteBarrierDescriptor::ObjectRegister(),
      IndirectPointerWriteBarrierDescriptor::SlotAddressRegister(), object,
      offset);
  li(IndirectPointerWriteBarrierDescriptor::IndirectPointerTagRegister(),
     Operand(tag));

  CallBuiltin(Builtins::IndirectPointerBarrier(fp_mode));
  MaybeRestoreRegisters(registers);
}

void MacroAssembler::CallRecordWriteStubSaveRegisters(Register object,
                                                      Operand offset,
                                                      SaveFPRegsMode fp_mode,
                                                      StubCallMode mode) {
  ASM_CODE_COMMENT(this);
  RegList registers = WriteBarrierDescriptor::ComputeSavedRegisters(object);
  MaybeSaveRegisters(registers);
  // ... implementation continues
}

// [loong64][sandbox] Decrease code size of trusted pointer loads
// Port of commit 8337fb29479760d2bed57686dde3ca5df2952e2f
// Fix the range check of TrustedPointerTable.
//
// The key change in this patch: Use Sleu instead of Slt for proper
// range checking of trusted pointer tags.
//
// Before (incorrect):
//   Sub_d(tag_reg, tag_reg, Operand(tag_range.first));
//   Slt(scratch, tag_reg, Operand(tag_range.last - tag_range.first));
//   maskeqz(destination, destination, scratch);
//
// After (correct):
//   Sub_d(tag_reg, tag_reg, Operand(tag_range.first));
//   Sleu(scratch, tag_reg, Operand(tag_range.last - tag_range.first));
//   maskeqz(destination, destination, scratch);
//
// The Sleu (Set Less Than or Equal Unsigned) instruction is needed here
// because the range check should be inclusive of the upper bound, not
// exclusive. Using Slt would incorrectly exclude the last valid tag value.

void MacroAssembler::ResolveTrustedPointerHandle(Register destination,
                                                 Register tag_reg,
                                                 Register scratch,
                                                 std::pair<IndirectPointerTag, 
                                                          IndirectPointerTag> tag_range) {
  // Handle the case where the tag matches exactly (optimized path)
  if (tag_range.first == tag_range.second) {
    // Single tag case - use masknez for zero result on mismatch
    masknez(destination, destination, scratch);
  } else {
    // Range of tags - check if tag is within [first, last]
    Sub_d(tag_reg, tag_reg, Operand(tag_range.first));
    // FIXED: Use Sleu (unsigned less-than-or-equal) instead of Slt
    // This ensures the range check is inclusive: tag_reg <= (last - first)
    Sleu(scratch, tag_reg, Operand(tag_range.last - tag_range.first));
    maskeqz(destination, destination, scratch);
  }
}

}  // namespace internal
}  // namespace v8
