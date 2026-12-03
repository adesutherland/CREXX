// cREXX License (MIT).
#include "RxirDialect.h"

#include "llvm/ADT/APInt.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinAttributes.h"
#include "mlir/IR/BuiltinTypes.h"

namespace crexx::rxir {

RxirDialect::RxirDialect(mlir::MLIRContext *context)
    : Dialect(getDialectNamespace(), context, mlir::TypeID::get<RxirDialect>()) {
  addOperations<BlockOp, ConstantOp, CheckedIntOp, AnchorOp, RecordOp>();
}

mlir::Operation *RxirDialect::materializeConstant(mlir::OpBuilder &builder,
                                                mlir::Attribute value,
                                                mlir::Type type,
                                                mlir::Location location) {
  auto integer = mlir::dyn_cast<mlir::IntegerAttr>(value);
  if (!integer || !type.isInteger(64) || integer.getType() != type)
    return nullptr;
  mlir::OperationState state(location, ConstantOp::getOperationName());
  state.addTypes(type);
  state.addAttribute("value", value);
  return builder.create(state);
}

mlir::LogicalResult ConstantOp::verify() {
  auto value = (*this)->getAttrOfType<mlir::IntegerAttr>("value");
  if (!(*this)->getResult(0).getType().isInteger(64) || !value ||
      value.getType() != (*this)->getResult(0).getType())
    return emitOpError("requires an exact i64 value and result");
  return mlir::success();
}

mlir::OpFoldResult ConstantOp::fold(llvm::ArrayRef<mlir::Attribute>) {
  return (*this)->getAttr("value");
}

mlir::LogicalResult CheckedIntOp::verify() {
  auto kind = (*this)->getAttrOfType<mlir::StringAttr>("kind");
  if (!kind || (kind.getValue() != "add" && kind.getValue() != "sub" &&
                kind.getValue() != "mul"))
    return emitOpError("requires checked add, sub or mul kind");
  if (!(*this)->getResult(0).getType().isInteger(64) ||
      getOperand(0).getType() != (*this)->getResult(0).getType() ||
      getOperand(1).getType() != (*this)->getResult(0).getType())
    return emitOpError("requires two i64 inputs and one i64 result");
  return mlir::success();
}

mlir::OpFoldResult CheckedIntOp::fold(llvm::ArrayRef<mlir::Attribute> operands) {
  if (operands.size() != 2)
    return {};
  auto left = mlir::dyn_cast_or_null<mlir::IntegerAttr>(operands[0]);
  auto right = mlir::dyn_cast_or_null<mlir::IntegerAttr>(operands[1]);
  if (!left || !right || left.getValue().getBitWidth() != 64 ||
      right.getValue().getBitWidth() != 64)
    return {};
  bool overflow = false;
  llvm::APInt result(64, 0);
  auto kind = (*this)->getAttrOfType<mlir::StringAttr>("kind").getValue();
  if (kind == "add")
    result = left.getValue().sadd_ov(right.getValue(), overflow);
  else if (kind == "sub")
    result = left.getValue().ssub_ov(right.getValue(), overflow);
  else
    result = left.getValue().smul_ov(right.getValue(), overflow);
  if (overflow)
    return {};
  return mlir::IntegerAttr::get((*this)->getResult(0).getType(), result);
}

} // namespace crexx::rxir
