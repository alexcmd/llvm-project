; A line that is only the expansion operator '%' (or expands to nothing) is an
; empty statement, and @CurSeg is empty before the first segment, as in ML.EXE.

; RUN: llvm-ml64 /nologo /c /Fo %t.obj %s | FileCheck %s
; RUN: llvm-objdump -s --section=.data %t.obj | FileCheck %s --check-prefix=DATA

%
%%
 %   
empty textequ <>
% empty
x textequ @CurSeg
%echo [x]
%echo [@CurSeg]
.data
db 1
end

; CHECK: []
; CHECK: []
; DATA: 0000 01
