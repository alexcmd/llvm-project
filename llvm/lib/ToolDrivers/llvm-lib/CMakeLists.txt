set(LLVM_LINK_COMPONENTS
  BinaryFormat
  BitReader
  Demangle
  Object
  Option
  Support
  )

set(LLVM_TARGET_DEFINITIONS Options.td)
tablegen(LLVM Options.inc -gen-opt-parser-defs)
add_public_tablegen_target(LibOptionsTableGen)

add_llvm_component_library(LLVMLibDriver
  LibDefCheck.cpp
  LibDiag.cpp
  LibDriver.cpp
  LibImplib.cpp
  LibRepro.cpp

  DEPENDS
  intrinsics_gen
  llvm_vcsrevision_h

  LINK_COMPONENTS
  BinaryFormat
  BitReader
  Demangle
  Object
  Option
  Support
  TargetParser
  WindowsDriver
  )
add_dependencies(LLVMLibDriver LibOptionsTableGen)
