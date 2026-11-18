// cREXX License (MIT). Opt-in native MLIR-backed llir transform.
#include "LlirImage.h"
#include "RxirDialect.h"

#include "llvm/ADT/SmallString.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/raw_ostream.h"
#include "mlir/IR/BuiltinAttributes.h"
#include "mlir/IR/MLIRContext.h"
#include "mlir/IR/Verifier.h"
#include "mlir/Pass/PassManager.h"
#include "mlir/Transforms/Passes.h"
#include <chrono>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
int64_t micros(Clock::time_point start, Clock::time_point end) {
  return std::chrono::duration_cast<std::chrono::microseconds>(end-start).count();
}
void writeFile(const std::string &path, llvm::StringRef bytes) {
  llvm::SmallString<256> temporary;
  int descriptor = -1;
  auto error = llvm::sys::fs::createUniqueFile(path + ".tmp-%%%%%%",descriptor,temporary);
  if (error) throw std::runtime_error("cannot create output: " + error.message());
  {
    llvm::raw_fd_ostream output(descriptor,true);
    output << bytes;
    output.flush();
    output.close();
    if (output.has_error()) {
      auto message = output.error().message();
      output.clear_error();
      (void)llvm::sys::fs::remove(temporary);
      throw std::runtime_error("cannot write output: " + message);
    }
  }
  error = llvm::sys::fs::rename(temporary,path);
  if (error) {
    (void)llvm::sys::fs::remove(temporary);
    throw std::runtime_error("cannot publish output: " + error.message());
  }
}
void usage() {
  llvm::errs() << "usage: rxir-opt INPUT.llir OUTPUT.llir [--no-opt] [--emit-mlir FILE]\n"
                  "  llir v2; checked crexx.g v1 int64 add/sub/mul; other operations anchored\n"
                  "  limits: 64 MiB input/output, 1,000,000 records plus pool entries\n";
}
} // namespace

int main(int argc, char **argv) {
  try {
    bool optimise = true;
    std::string diagnostic;
    std::vector<std::string> paths;
    for (int i = 1; i < argc; ++i) {
      std::string arg = argv[i];
      if (arg == "--help" || arg == "-h") { usage(); return 0; }
      if (arg == "--no-opt") optimise = false;
      else if (arg == "--emit-mlir") {
        if (++i >= argc || !diagnostic.empty()) { usage(); return 2; }
        diagnostic = argv[i];
      } else if (!arg.empty() && arg[0] == '-') { usage(); return 2; }
      else paths.push_back(std::move(arg));
    }
    if (paths.size() != 2 || (!diagnostic.empty() && (diagnostic == paths[0] || diagnostic == paths[1]))) {
      usage(); return 2;
    }
    uint64_t size = 0;
    if (auto error = llvm::sys::fs::file_size(paths[0],size))
      throw std::runtime_error("cannot stat input: " + error.message());
    if (size > crexx::rxir::Image::byteLimit)
      throw std::runtime_error("input exceeds 64 MiB prototype limit");
    auto readStart = Clock::now();
    auto buffer = llvm::MemoryBuffer::getFile(paths[0],false,false);
    if (!buffer) throw std::runtime_error("cannot read input: " + buffer.getError().message());
    std::string input = (*buffer)->getBuffer().str();
    auto importStart = Clock::now();
    auto image = crexx::rxir::Image::decode(input);
    mlir::MLIRContext context;
    context.loadDialect<crexx::rxir::RxirDialect>();
    auto module = crexx::rxir::importImage(context,image,input);
    auto optimiseStart = Clock::now();
    if (optimise) {
      mlir::PassManager passes(&context);
      passes.enableVerifier(true);
      passes.addPass(mlir::createCanonicalizerPass());
      if (mlir::failed(passes.run(*module)))
        throw std::runtime_error("MLIR canonicalization failed");
    }
    auto exportStart = Clock::now();
    if (mlir::failed(mlir::verify(*module)))
      throw std::runtime_error("MLIR verification failed before export");
    auto preserved = (*module)->getAttrOfType<mlir::StringAttr>("rxir.llir_image");
    if (!preserved || preserved.getValue() != input)
      throw std::runtime_error("native pipeline changed lossless wire backing");
    uint64_t folded = optimise ? crexx::rxir::exportFolds(*module,image) : 0;
    // A transport-only C/control arm is byte-identical, including all metadata.
    std::string output = folded ? image.encode() : input;
    auto exportEnd = Clock::now();
    if (!diagnostic.empty()) {
      std::string text;
      llvm::raw_string_ostream stream(text);
      module->print(stream);
      stream << '\n';
      stream.flush();
      writeFile(diagnostic,text);
    }
    writeFile(paths[1],output);
    llvm::outs() << "rxir-opt: folded=" << folded
                 << " read_us=" << micros(readStart,importStart)
                 << " import_us=" << micros(importStart,optimiseStart)
                 << " optimise_us=" << micros(optimiseStart,exportStart)
                 << " export_us=" << micros(exportStart,exportEnd)
                 << " input_bytes=" << input.size() << " output_bytes=" << output.size() << '\n';
    return 0;
  } catch (const std::exception &error) {
    llvm::errs() << "rxir-opt: " << error.what() << '\n';
    return 1;
  }
}
