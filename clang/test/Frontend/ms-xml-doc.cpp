// CL-DOC: cl /doc writes an .xdc file per C++ source. Expected output and
// warnings: cl 14.51 /doc /W4 on the same sources (black-box probes).
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/d01.xdc %t/d01.cpp
// RUN: FileCheck --check-prefix=D01 --input-file=%t/d01.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/d02.xdc %t/d02.cpp
// RUN: FileCheck --check-prefix=D02 --input-file=%t/d02.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/d03.xdc %t/d03.cpp
// RUN: FileCheck --check-prefix=D03 --input-file=%t/d03.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/d04.xdc %t/d04.cpp
// RUN: FileCheck --check-prefix=D04 --input-file=%t/d04.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/d05.xdc %t/d05.cpp
// RUN: FileCheck --check-prefix=D05 --input-file=%t/d05.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/d06.xdc %t/d06.cpp
// RUN: FileCheck --check-prefix=D06 --input-file=%t/d06.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/d07.xdc %t/d07.cpp
// RUN: FileCheck --check-prefix=D07 --input-file=%t/d07.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/d08.xdc %t/d08.cpp
// RUN: FileCheck --check-prefix=D08 --input-file=%t/d08.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/d09.xdc %t/d09.cpp
// RUN: FileCheck --check-prefix=D09 --input-file=%t/d09.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/e01.xdc %t/e01.cpp
// RUN: FileCheck --check-prefix=E01 --input-file=%t/e01.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/e02.xdc %t/e02.cpp
// RUN: FileCheck --check-prefix=E02 --input-file=%t/e02.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/g01.xdc %t/g01.cpp
// RUN: FileCheck --check-prefix=G01 --input-file=%t/g01.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/g02.xdc %t/g02.cpp
// RUN: FileCheck --check-prefix=G02 --input-file=%t/g02.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/g03.xdc %t/g03.cpp
// RUN: FileCheck --check-prefix=G03 --input-file=%t/g03.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/g04.xdc %t/g04.cpp
// RUN: FileCheck --check-prefix=G04 --input-file=%t/g04.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/g05.xdc %t/g05.cpp
// RUN: FileCheck --check-prefix=G05 --input-file=%t/g05.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/g06.xdc %t/g06.cpp
// RUN: FileCheck --check-prefix=G06 --input-file=%t/g06.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h01.xdc %t/h01.cpp
// RUN: FileCheck --check-prefix=H01 --input-file=%t/h01.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h02.xdc %t/h02.cpp
// RUN: FileCheck --check-prefix=H02 --input-file=%t/h02.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h03.xdc %t/h03.cpp
// RUN: FileCheck --check-prefix=H03 --input-file=%t/h03.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h04.xdc %t/h04.cpp
// RUN: FileCheck --check-prefix=H04 --input-file=%t/h04.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h05.xdc %t/h05.cpp
// RUN: FileCheck --check-prefix=H05 --input-file=%t/h05.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h06.xdc %t/h06.cpp
// RUN: FileCheck --check-prefix=H06 --input-file=%t/h06.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h07.xdc %t/h07.cpp
// RUN: FileCheck --check-prefix=H07 --input-file=%t/h07.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h08.xdc %t/h08.cpp
// RUN: FileCheck --check-prefix=H08 --input-file=%t/h08.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h09.xdc %t/h09.cpp
// RUN: FileCheck --check-prefix=H09 --input-file=%t/h09.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h10.xdc %t/h10.cpp
// RUN: FileCheck --check-prefix=H10 --input-file=%t/h10.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h11.xdc %t/h11.cpp
// RUN: FileCheck --check-prefix=H11 --input-file=%t/h11.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h12.xdc %t/h12.cpp
// RUN: FileCheck --check-prefix=H12 --input-file=%t/h12.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h13.xdc %t/h13.cpp
// RUN: FileCheck --check-prefix=H13 --input-file=%t/h13.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h14.xdc %t/h14.cpp
// RUN: FileCheck --check-prefix=H14 --input-file=%t/h14.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h15.xdc %t/h15.cpp
// RUN: FileCheck --check-prefix=H15 --input-file=%t/h15.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h16.xdc %t/h16.cpp
// RUN: FileCheck --check-prefix=H16 --input-file=%t/h16.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -fdelayed-template-parsing -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -verify -fms-xml-doc-file=%t/h12late.xdc %t/h12.cpp
// RUN: FileCheck --check-prefix=H12 --input-file=%t/h12late.xdc %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -fms-xml-doc-file=%t/nodir/x.xdc %t/d01.cpp 2>&1 | FileCheck --check-prefix=NOPEN %s
// NOPEN: warning: XML document comment: {{.*}}x.xdc - access denied: The system cannot find the path specified.
// cl /doc: and /doc:x.xdc (names ":.xdc", ":x.xdc"): C4632, no file, no NTFS stream.
// RUN: mkdir -p %t/colon && cd %t/colon && %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -fms-xml-doc-file=:.xdc %t/d01.cpp 2>&1 | FileCheck --check-prefix=COLON %s
// RUN: cd %t/colon && %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++17 -fsyntax-only -Wmicrosoft-xml-doc -fms-xml-doc-file=:x.xdc %t/d01.cpp 2>&1 | FileCheck --check-prefix=COLONX %s
// COLON: warning: XML document comment: :.xdc - access denied: The filename, directory name, or volume label syntax is incorrect.
// COLONX: warning: XML document comment: :x.xdc - access denied: The filename, directory name, or volume label syntax is incorrect.

// D01: <?xml version="1.0"?><doc>
// D01-NEXT: <members>
// D01-NEXT: <member name="M:t1(System.Boolean,System.SByte!System.Runtime.CompilerServices.IsSignUnspecifiedByte,System.SByte,System.Byte,System.Int16,System.UInt16,System.Int32,System.UInt32,System.Int32!System.Runtime.CompilerServices.IsLong,System.UInt32!System.Runtime.CompilerServices.IsLong,System.Int64,System.UInt64,System.Single,System.Double,System.Double!System.Runtime.CompilerServices.IsLong,System.Char)" decl="true" source="{{.*}}d01.cpp" line="1">
// D01-NEXT: <summary>types</summary>
// D01-NEXT: </member>
// D01-NEXT: <member name="M:t2(System.Char,System.UInt32,System.Void*,System.Void!System.Runtime.CompilerServices.IsConst*,System.Int32|System.Runtime.CompilerServices.IsVolatile*,System.Int32**,System.Int32(*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)[N3],System.Int32*,System.Int32*!System.Runtime.CompilerServices.IsImplicitlyDereferenced,System.Int32!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d01.cpp" line="3">
// D01-NEXT: <summary>more types</summary>
// D01-NEXT: </member>
// D01-NEXT: <member name="M:t3(=FUNC:System.Int32(System.Int32,System.SByte!System.Runtime.CompilerServices.IsSignUnspecifiedByte),=FUNC:System.Void,System.Int32(*)[N5])" decl="true" source="{{.*}}d01.cpp" line="5">
// D01-NEXT: <summary>fn ptr</summary>
// D01-NEXT: </member>
// D01-NEXT: <member name="M:t4(System.Int32 S::*, S::*(System.Int32),S,S*,S!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d01.cpp" line="8">
// D01-NEXT: <summary>member ptrs</summary>
// D01-NEXT: </member>
// D01-NEXT: <member name="M:t5(En,Ec)" decl="true" source="{{.*}}d01.cpp" line="11">
// D01-NEXT: <summary>enums</summary>
// D01-NEXT: </member>
// D01-NEXT: <member name="M:t6" decl="true" source="{{.*}}d01.cpp" line="13">
// D01-NEXT: <summary>no params</summary>
// D01-NEXT: </member>
// D01-NEXT: <member name="M:t7" decl="true" source="{{.*}}d01.cpp" line="15">
// D01-NEXT: <summary>void params</summary>
// D01-NEXT: </member>
// D01-NEXT: <member name="M:t8(System.Int32,BTEllipsis)" decl="true" source="{{.*}}d01.cpp" line="17">
// D01-NEXT: <summary>variadic</summary>
// D01-NEXT: </member>
// D01-NEXT: <member name="M:t9(&lt;unknown type&gt;)" decl="true" source="{{.*}}d01.cpp" line="19">
// D01-NEXT: <summary>nullptr_t and auto ret</summary>
// D01-NEXT: </member>
// D01-NEXT: <member name="M:t10(System.Int64,System.UInt64,System.SByte!System.Runtime.CompilerServices.IsSignUnspecifiedByte,System.Int16,System.Int32)" decl="true" source="{{.*}}d01.cpp" line="21">
// D01-NEXT: <summary>int128 and size_t</summary>
// D01-NEXT: </member>
// D01-NEXT: </members>
// D01-NEXT: </doc>

// D02: <?xml version="1.0"?><doc>
// D02-NEXT: <members>
// D02-NEXT: <member name="T:O" decl="false" source="{{.*}}d02.cpp" line="1">
// D02-NEXT: <summary>Ops</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Assign(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="3">
// D02-NEXT: <summary>a</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Equality(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="5">
// D02-NEXT: <summary>b</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Inequality(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="7">
// D02-NEXT: <summary>c</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_LessThan(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="9">
// D02-NEXT: <summary>d</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_GreaterThan(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="11">
// D02-NEXT: <summary>e</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_LessThanOrEqual(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="13">
// D02-NEXT: <summary>f</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_GreaterThanOrEqual(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="15">
// D02-NEXT: <summary>g</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Subtraction(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="17">
// D02-NEXT: <summary>h</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_UnaryNegation" decl="true" source="{{.*}}d02.cpp" line="19">
// D02-NEXT: <summary>i</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Multiply(System.Int32)" decl="true" source="{{.*}}d02.cpp" line="21">
// D02-NEXT: <summary>j</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Division(System.Int32)" decl="true" source="{{.*}}d02.cpp" line="23">
// D02-NEXT: <summary>k</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Modulus(System.Int32)" decl="true" source="{{.*}}d02.cpp" line="25">
// D02-NEXT: <summary>l</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Increment" decl="true" source="{{.*}}d02.cpp" line="27">
// D02-NEXT: <summary>m</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Increment(System.Int32)" decl="true" source="{{.*}}d02.cpp" line="29">
// D02-NEXT: <summary>n</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Decrement" decl="true" source="{{.*}}d02.cpp" line="31">
// D02-NEXT: <summary>o</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Subscript(System.Int32)" decl="true" source="{{.*}}d02.cpp" line="33">
// D02-NEXT: <summary>p</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_FunctionCall(System.Int32,System.Int32)" decl="true" source="{{.*}}d02.cpp" line="35">
// D02-NEXT: <summary>q</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Implicit~System.Int32" decl="true" source="{{.*}}d02.cpp" line="37">
// D02-NEXT: <summary>r</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Explicit~System.Boolean" decl="true" source="{{.*}}d02.cpp" line="39">
// D02-NEXT: <summary>s</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_AdditionAssignment(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="41">
// D02-NEXT: <summary>t</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_LeftShiftAssignment(System.Int32)" decl="true" source="{{.*}}d02.cpp" line="43">
// D02-NEXT: <summary>u</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_LeftShift(System.Int32)" decl="true" source="{{.*}}d02.cpp" line="45">
// D02-NEXT: <summary>v</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_RightShift(System.Int32)" decl="true" source="{{.*}}d02.cpp" line="47">
// D02-NEXT: <summary>w</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_LogicalNot" decl="true" source="{{.*}}d02.cpp" line="49">
// D02-NEXT: <summary>x</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_OnesComplement" decl="true" source="{{.*}}d02.cpp" line="51">
// D02-NEXT: <summary>y</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_BitwiseAnd(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="53">
// D02-NEXT: <summary>z</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_BitwiseOr(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="55">
// D02-NEXT: <summary>z1</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_ExclusiveOr(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="57">
// D02-NEXT: <summary>z2</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_LogicalAnd(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="59">
// D02-NEXT: <summary>z3</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_LogicalOr(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="61">
// D02-NEXT: <summary>z4</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_MemberSelection" decl="true" source="{{.*}}d02.cpp" line="63">
// D02-NEXT: <summary>z5</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_PointerDereference" decl="true" source="{{.*}}d02.cpp" line="65">
// D02-NEXT: <summary>z6</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_AddressOf" decl="true" source="{{.*}}d02.cpp" line="67">
// D02-NEXT: <summary>z7</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Comma(System.Int32)" decl="true" source="{{.*}}d02.cpp" line="69">
// D02-NEXT: <summary>z8</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.new(System.UInt64)" decl="true" source="{{.*}}d02.cpp" line="71">
// D02-NEXT: <summary>z9</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.delete(System.Void*)" decl="true" source="{{.*}}d02.cpp" line="73">
// D02-NEXT: <summary>z10</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.new[](System.UInt64)" decl="true" source="{{.*}}d02.cpp" line="75">
// D02-NEXT: <summary>z11</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.delete[](System.Void*)" decl="true" source="{{.*}}d02.cpp" line="77">
// D02-NEXT: <summary>z12</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_SubtractionAssignment(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="79">
// D02-NEXT: <summary>z13</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_MultiplicationAssignment(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="81">
// D02-NEXT: <summary>z14</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_DivisionAssignment(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="83">
// D02-NEXT: <summary>z15</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_ModulusAssignment(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="85">
// D02-NEXT: <summary>z16</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_BitwiseAndAssignment(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="87">
// D02-NEXT: <summary>z17</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_BitwiseOrAssignment(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="89">
// D02-NEXT: <summary>z18</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_ExclusiveOrAssignment(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="91">
// D02-NEXT: <summary>z19</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_RightShiftAssignment(System.Int32)" decl="true" source="{{.*}}d02.cpp" line="93">
// D02-NEXT: <summary>z20</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.-&gt;*(System.Int32)" decl="true" source="{{.*}}d02.cpp" line="95">
// D02-NEXT: <summary>z21</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_UnaryPlus" decl="true" source="{{.*}}d02.cpp" line="97">
// D02-NEXT: <summary>z22</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:O.op_Assign(O*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="99">
// D02-NEXT: <summary>z23</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:op_Addition(O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced,O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="102">
// D02-NEXT: <summary>free op</summary>
// D02-NEXT: </member>
// D02-NEXT: <member name="M:op_LessThan(System.Int32,O!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d02.cpp" line="104">
// D02-NEXT: <summary>spaceship-free</summary>
// D02-NEXT: </member>
// D02-NEXT: </members>
// D02-NEXT: </doc>

// D03: <?xml version="1.0"?><doc>
// D03-NEXT: <members>
// D03-NEXT: <member name="M:A.V1.inl" decl="true" source="{{.*}}d03.cpp" line="6">
// D03-NEXT: <summary>inline ns fn</summary>
// D03-NEXT: </member>
// D03-NEXT: <member name="T:A.B.C.D" decl="false" source="{{.*}}d03.cpp" line="15">
// D03-NEXT: <summary>c++17 ns</summary>
// D03-NEXT: </member>
// D03-NEXT: <member name="M:use(A.B.C.D,A.B.C.D*)" decl="true" source="{{.*}}d03.cpp" line="18">
// D03-NEXT: <summary>uses</summary>
// D03-NEXT: </member>
// D03-NEXT: <member name="M:cfn(System.Int32)" decl="true" source="{{.*}}d03.cpp" line="21">
// D03-NEXT: <summary>extern C</summary>
// D03-NEXT: </member>
// D03-NEXT: <member name="M:sfn2(System.Int32)" decl="false" source="{{.*}}d03.cpp" line="25">
// D03-NEXT: <summary>static fn</summary>
// D03-NEXT: </member>
// D03-NEXT: </members>
// D03-NEXT: </doc>

// D04: <?xml version="1.0"?><doc>
// D04-NEXT: <members>
// D04-NEXT: <member name="T:Outer" decl="false" source="{{.*}}d04.cpp" line="1">
// D04-NEXT: <summary>Outer</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="T:Outer.In1" decl="false" source="{{.*}}d04.cpp" line="4">
// D04-NEXT: <summary>In1</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="T:Outer.In1.In2" decl="false" source="{{.*}}d04.cpp" line="7">
// D04-NEXT: <summary>In2</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="M:Outer.In1.In2.deep(Outer.In1.In2*,Outer.In1*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d04.cpp" line="9">
// D04-NEXT: <summary>deep</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="T:Outer.In1.K" decl="false" source="{{.*}}d04.cpp" line="12">
// D04-NEXT: <summary>enum in class</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="D:Outer.In1.TT" decl="false" source="{{.*}}d04.cpp" line="14">
// D04-NEXT: <summary>typedef</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="M:Outer.sm(Outer.In1.K,System.Int32,System.Double)" decl="true" source="{{.*}}d04.cpp" line="19">
// D04-NEXT: <summary>static method</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="M:Outer.vm" decl="true" source="{{.*}}d04.cpp" line="21">
// D04-NEXT: <summary>virtual</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="M:Outer.pv" decl="false" source="{{.*}}d04.cpp" line="23">
// D04-NEXT: <summary>pure</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="T:Outer.U" decl="false" source="{{.*}}d04.cpp" line="25">
// D04-NEXT: <summary>union</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="F:Outer.uf" decl="false" source="{{.*}}d04.cpp" line="27">
// D04-NEXT: <summary>member union field</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="F:Outer.bf" decl="false" source="{{.*}}d04.cpp" line="29">
// D04-NEXT: <summary>bitfield</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="F:Outer.csm" decl="false" source="{{.*}}d04.cpp" line="31">
// D04-NEXT: <summary>const static</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="M:Outer.inl" decl="false" source="{{.*}}d04.cpp" line="33">
// D04-NEXT: <summary>defined inline</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="F:Outer.priv" decl="false" source="{{.*}}d04.cpp" line="36">
// D04-NEXT: <summary>private</summary>
// D04-NEXT: </member>
// D04-NEXT: <member name="M:Outer.vm" decl="false" source="{{.*}}d04.cpp" line="39">
// D04-NEXT: <summary>out of line def</summary>
// D04-NEXT: </member>
// D04-NEXT: </members>
// D04-NEXT: </doc>

// D05: <?xml version="1.0"?><doc>
// D05-NEXT: <members>
// D05-NEXT: <member name="T:TS{System.Int32}" decl="false" source="{{.*}}d05.cpp" line="10">
// D05-NEXT: <summary>explicit specialization</summary>
// D05-NEXT: </member>
// D05-NEXT: <member name="M:ut(TS{System.Int32},TS&lt;System.Double&gt;*,TS&lt;TS&lt;System.SByte!System.Runtime.CompilerServices.IsSignUnspecifiedByte&gt;&gt;)" decl="true" source="{{.*}}d05.cpp" line="12">
// D05-NEXT: <summary>uses template</summary>
// D05-NEXT: </member>
// D05-NEXT: <member name="M:ui" decl="false" source="{{.*}}d05.cpp" line="14">
// D05-NEXT: <summary>instantiation used</summary>
// D05-NEXT: </member>
// D05-NEXT: <member name="T:Q" decl="false" source="{{.*}}d05.cpp" line="16">
// D05-NEXT: <summary>non-template member of non-template using template param</summary>
// D05-NEXT: </member>
// D05-NEXT: </members>
// D05-NEXT: </doc>

// D06: <?xml version="1.0"?><doc>
// D06-NEXT: <members>
// D06-NEXT: <member name="M:a1" decl="true" source="{{.*}}d06.cpp" line="1">
// D06-NEXT: <summary>no space</summary>
// D06-NEXT: </member>
// D06-NEXT: <member name="M:a2" decl="true" source="{{.*}}d06.cpp" line="3">
// D06-NEXT:   <summary>three spaces</summary>
// D06-NEXT: </member>
// D06-NEXT: <member name="M:a3" decl="true" source="{{.*}}d06.cpp" line="5">
// D06-NEXT: <summary>indented</summary>
// D06-NEXT: </member>
// D06-NEXT: <member name="M:a4" decl="true" source="{{.*}}d06.cpp" line="7">
// D06-NEXT: <summary>
// D06-NEXT: multi line
// D06-NEXT: </summary>
// D06-NEXT: <remarks>r</remarks>
// D06-NEXT: </member>
// D06-NEXT: <member name="M:a5" decl="true" source="{{.*}}d06.cpp" line="12">
// D06-NEXT: <summary>star block</summary>
// D06-NOT: {{[^[:space:]]}}
// D06: </member>
// D06-NEXT: <member name="M:a6" decl="true" source="{{.*}}d06.cpp" line="16">
// D06-NEXT: <summary>one</summary>
// D06-NEXT:     <remarks>two</remarks> 
// D06-NEXT: </member>
// D06-NEXT: <member name="M:a9" decl="true" source="{{.*}}d06.cpp" line="23">
// D06-NEXT: <summary>blank line between</summary>
// D06-NEXT: </member>
// D06-NEXT: <member name="M:a10" decl="true" source="{{.*}}d06.cpp" line="26">
// D06-NEXT: <summary>comment then plain</summary>
// D06-NEXT: </member>
// D06-NEXT: <member name="M:a13" decl="false" source="{{.*}}d06.cpp" line="31">
// D06-NEXT: <summary>two decls</summary>
// D06-NEXT: </member>
// D06-NEXT: <member name="F:v1" decl="false" source="{{.*}}d06.cpp" line="33">
// D06-NEXT: <summary>var two</summary>
// D06-NEXT: </member>
// D06-NEXT: <member name="M:a15" decl="true" source="{{.*}}d06.cpp" line="35">
// D06-NEXT: plain text no tags
// D06-NEXT: </member>
// D06-NEXT: <member name="M:a17" decl="true" source="{{.*}}d06.cpp" line="39">
// D06-NEXT: <summary>tab	inside</summary>
// D06-NEXT: </member>
// D06-NEXT: <member name="M:a18" decl="true" source="{{.*}}d06.cpp" line="41">
// D06-NEXT: &lt;escaped&gt; &amp; "quotes" 'apos'
// D06-NEXT: </member>
// D06-NEXT: </members>
// D06-NEXT: </doc>

// D07: <?xml version="1.0"?><doc>
// D07-NEXT: <members>
// D07-NEXT: <!-- Discarding badly formed XML document comment for member 'M:b1'. -->
// D07-NEXT: <!-- Discarding badly formed XML document comment for member 'M:b2'. -->
// D07-NEXT: <!-- Discarding badly formed XML document comment for member 'M:b3'. -->
// D07-NEXT: <!-- Discarding badly formed XML document comment for member 'M:b4'. -->
// D07-NEXT: <member name="M:b5(System.Int32)" decl="true" source="{{.*}}d07.cpp" line="9">
// D07-NEXT: <param name="zz">no such param</param>
// D07-NEXT: </member>
// D07-NEXT: <member name="M:b6(System.Int32)" decl="true" source="{{.*}}d07.cpp" line="11">
// D07-NEXT: <param>no name</param>
// D07-NEXT: </member>
// D07-NEXT: <member name="M:b7" decl="true" source="{{.*}}d07.cpp" line="13">
// D07-NEXT: <summary>ok</summary>
// D07-NEXT: </member>
// D07-NEXT: <!-- Discarding badly formed XML document comment for member 'M:b8'. -->
// D07-NEXT: <member name="M:b9" decl="true" source="{{.*}}d07.cpp" line="17">
// D07-NEXT: text only
// D07-NEXT: </member>
// D07-NEXT: <member name="M:b10" decl="true" source="{{.*}}d07.cpp" line="19">
// D07-NEXT: <summary>x</summary>
// D07-NEXT: <summary>dup</summary>
// D07-NEXT: </member>
// D07-NEXT: <member name="M:b11" decl="true" source="{{.*}}d07.cpp" line="22">
// D07-NEXT: <unknowntag>u</unknowntag>
// D07-NEXT: </member>
// D07-NEXT: <member name="M:b12(System.Int32)" decl="true" source="{{.*}}d07.cpp" line="24">
// D07-NEXT: <param name="a">a</param>
// D07-NEXT: <param name="a">a again</param>
// D07-NEXT: </member>
// D07-NEXT: <member name="M:b13" decl="true" source="{{.*}}d07.cpp" line="27">
// D07-NEXT: <typeparam name="T">t</typeparam>
// D07-NEXT: </member>
// D07-NEXT: <member name="M:b14" decl="true" source="{{.*}}d07.cpp" line="29">
// D07-NEXT: <see cref="M:b7"/>
// D07-NEXT: </member>
// D07-NEXT: <member name="M:b15" decl="true" source="{{.*}}d07.cpp" line="31">
// D07-NEXT: <see cref="!:nosuch"/>
// D07-NEXT: </member>
// D07-NEXT: </members>
// D07-NEXT: </doc>

// D08: <?xml version="1.0"?><doc>
// D08-NEXT: <members>
// D08-NEXT: <member name="F:E1" decl="false" source="{{.*}}d08.cpp" line="3">
// D08-NEXT: <summary>e1</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="F:E2" decl="false" source="{{.*}}d08.cpp" line="5">
// D08-NEXT: <summary>e2</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="T:E" decl="false" source="{{.*}}d08.cpp" line="1">
// D08-NEXT: <summary>enum E</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="F:S1" decl="false" source="{{.*}}d08.cpp" line="10">
// D08-NEXT: <summary>s1</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="T:SE" decl="false" source="{{.*}}d08.cpp" line="8">
// D08-NEXT: <summary>scoped enum</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="T:Fwd" decl="true" source="{{.*}}d08.cpp" line="13">
// D08-NEXT: <summary>forward class</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="F:ev" decl="false" source="{{.*}}d08.cpp" line="15">
// D08-NEXT: <summary>extern var</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="D:ULL" decl="false" source="{{.*}}d08.cpp" line="17">
// D08-NEXT: <summary>global typedef</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="T:MT" decl="false" source="{{.*}}d08.cpp" line="19">
// D08-NEXT: <summary>struct with member template</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="M:fr(MT*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}d08.cpp" line="23">
// D08-NEXT: <summary>friend fn</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="M:MT.st(System.Int32)" decl="true" source="{{.*}}d08.cpp" line="25">
// D08-NEXT: <summary>static method</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="M:MT.rq" decl="true" source="{{.*}}d08.cpp" line="27">
// D08-NEXT: <summary>ref qualified</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="M:MT.ne" decl="true" source="{{.*}}d08.cpp" line="29">
// D08-NEXT: <summary>noexcept</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="M:MT.#ctor(MT!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="false" source="{{.*}}d08.cpp" line="31">
// D08-NEXT: <summary>deleted</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="M:MT.#ctor(System.Int32)" decl="true" source="{{.*}}d08.cpp" line="33">
// D08-NEXT: <summary>defaulted</summary>
// D08-NEXT: <summary>explicit ctor</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="M:loc" decl="false" source="{{.*}}d08.cpp" line="38">
// D08-NEXT: <summary>fn with local</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="M:ta(TS2{System.SByte!System.Runtime.CompilerServices.IsSignUnspecifiedByte,0x3},TS2&lt;System.Int32,0x7&gt;*,TS2&lt;E,0x1&gt;*)" decl="true" source="{{.*}}d08.cpp" line="48">
// D08-NEXT: <summary>tmpl args</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="T:Def" decl="false" source="{{.*}}d08.cpp" line="50">
// D08-NEXT: <summary>defined struct with comment</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="F:garr" decl="false" source="{{.*}}d08.cpp" line="52">
// D08-NEXT: <summary>c array global</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="M:rp(System.Char!System.Runtime.CompilerServices.IsConst*,System.UInt16!System.Runtime.CompilerServices.IsConst*)" decl="true" source="{{.*}}d08.cpp" line="54">
// D08-NEXT: <summary>fn returning ptr</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="M:cp(System.Int32*!System.Runtime.CompilerServices.IsConst,System.Int32!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsConst)" decl="true" source="{{.*}}d08.cpp" line="56">
// D08-NEXT: <summary>const ptr</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="F:sg" decl="false" source="{{.*}}d08.cpp" line="62">
// D08-NEXT: <summary>static global</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="T:S2" decl="true" source="{{.*}}d08.cpp" line="64">
// D08-NEXT: <summary>struct S2</summary>
// D08-NEXT: </member>
// D08-NEXT: <member name="T:S2" decl="false" source="{{.*}}d08.cpp" line="66">
// D08-NEXT: <summary>struct S2 def</summary>
// D08-NEXT: </member>
// D08-NEXT: </members>
// D08-NEXT: </doc>

// D09: <?xml version="1.0"?><doc>
// D09-NEXT: <members>
// D09-NEXT: <!-- Discarding badly formed XML document comment for member 'M:c1'. -->
// D09-NEXT: <!-- Discarding badly formed XML document comment for member 'M:c2'. -->
// D09-NEXT: <!-- Discarding badly formed XML document comment for member 'M:c3'. -->
// D09-NEXT: <!-- Discarding badly formed XML document comment for member 'M:c4'. -->
// D09-NEXT: <!-- Discarding badly formed XML document comment for member 'M:c5'. -->
// D09-NEXT: <!-- Discarding badly formed XML document comment for member 'M:c6'. -->
// D09-NEXT: <!-- Discarding badly formed XML document comment for member 'M:c7'. -->
// D09-NEXT: <!-- Discarding badly formed XML document comment for member 'M:c8'. -->
// D09-NEXT: <!-- Discarding badly formed XML document comment for member 'M:c9'. -->
// D09-NEXT: <!-- Discarding badly formed XML document comment for member 'M:c10'. -->
// D09-NEXT: <!-- Discarding badly formed XML document comment for member 'M:c11'. -->
// D09-NEXT: <member name="M:c12" decl="true" source="{{.*}}d09.cpp" line="26">
// D09-NEXT: <?pi x?>
// D09-NEXT: </member>
// D09-NEXT: <member name="M:c13" decl="true" source="{{.*}}d09.cpp" line="29">
// D09-NEXT: <see cref="T:N.K"/> <see cref="M:N.K.kk(System.Int32)"/> <see cref="M:N.nf"/> <see cref="!:N.K"/> <see cref="!:T:N.K"/> <seealso cref="M:c1"/> <see cref="F:N.K.kf"/> <see cref="!:int"/>
// D09-NEXT: </member>
// D09-NEXT: <member name="M:c14(System.Int32)" decl="true" source="{{.*}}d09.cpp" line="31">
// D09-NEXT: <para>x</para><param name="p">p</param><exception cref="T:N.K">e</exception><permission cref="M:c1">x</permission>
// D09-NEXT: </member>
// D09-NEXT: </members>
// D09-NEXT: </doc>

// E01: <?xml version="1.0"?><doc>
// E01-NEXT: <members>
// E01-NEXT: <member name="M:hf(System.Int32)" decl="true" source="{{.*}}h1.h" line="1">
// E01-NEXT: <summary>from header</summary>
// E01-NEXT: </member>
// E01-NEXT: <member name="M:e1" decl="true" source="{{.*}}e01.cpp" line="3">
// E01-NEXT: <see cref="!:later"/>
// E01-NEXT: </member>
// E01-NEXT: <!-- Discarding badly formed XML document comment for member 'M:e2'. -->
// E01-NEXT: <member name="M:e3" decl="true" source="{{.*}}e01.cpp" line="7">
// E01-NEXT: <a>x</a><b>y</b>
// E01-NEXT: </member>
// E01-NEXT: <member name="M:e4" decl="true" source="{{.*}}e01.cpp" line="9">
// E01-NEXT: <a x="1" y="2">t</a>
// E01-NEXT: </member>
// E01-NEXT: <member name="M:e5" decl="true" source="{{.*}}e01.cpp" line="11">
// E01-NEXT: <see cref="M:hf(System.Int32)"/> <see cref="M:e1"/> <see cref="!:ns::f"/> <see cref="!:ns::C::C"/> <see cref="!:ns::C::~C"/> <see cref="!:ns::C::operator=="/>
// E01-NEXT: </member>
// E01-NEXT: <member name="M:later" decl="true" source="{{.*}}e01.cpp" line="14">
// E01-NEXT: <summary>later</summary>
// E01-NEXT: </member>
// E01-NEXT: <member name="M:ov(System.Int32)" decl="true" source="{{.*}}e01.cpp" line="16">
// E01-NEXT: <summary>overload 1</summary>
// E01-NEXT: </member>
// E01-NEXT: <member name="M:ov(System.Double)" decl="true" source="{{.*}}e01.cpp" line="18">
// E01-NEXT: <summary>overload 2</summary>
// E01-NEXT: </member>
// E01-NEXT: <member name="M:e6" decl="true" source="{{.*}}e01.cpp" line="20">
// E01-NEXT: <see cref="M:ov(System.Int32)"/>
// E01-NEXT: </member>
// E01-NEXT: <!-- Discarding badly formed XML document comment for member 'M:e7'. -->
// E01-NEXT: <member name="M:e8" decl="true" source="{{.*}}e01.cpp" line="24">
// E01-NEXT: <a>]]&gt;</a>
// E01-NEXT: </member>
// E01-NEXT: </members>
// E01-NEXT: </doc>

// E02: <?xml version="1.0"?><doc>
// E02-NEXT: <members>
// E02-NEXT: <member name="M:f1" decl="true" source="{{.*}}e02.cpp" line="1">
// E02-NEXT: x &gt; y and a "q" 'p'
// E02-NEXT: </member>
// E02-NEXT: <member name="M:f2" decl="true" source="{{.*}}e02.cpp" line="3">
// E02-NEXT: <a>AB"'&amp;&lt;&gt;</a>
// E02-NEXT: </member>
// E02-NEXT: <member name="M:f3" decl="true" source="{{.*}}e02.cpp" line="5">
// E02-NEXT: <a x="1" y="a&amp;b&quot;c" z="&lt;'">t</a>
// E02-NEXT: </member>
// E02-NEXT: <member name="M:f4" decl="true" source="{{.*}}e02.cpp" line="7">
// E02-NEXT: <a/> <b/> <c></c> <d x="1"/>
// E02-NEXT: </member>
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f5'. -->
// E02-NEXT: <member name="M:f6" decl="true" source="{{.*}}e02.cpp" line="11">
// E02-NEXT: <?pi x  ?>
// E02-NEXT: </member>
// E02-NEXT: <member name="M:f7" decl="true" source="{{.*}}e02.cpp" line="13">
// E02-NEXT: <a>	tab</a>
// E02-NEXT: </member>
// E02-NEXT: <member name="M:f8" decl="true" source="{{.*}}e02.cpp" line="15">
// E02-NEXT: <a x="&#xA;	n"/>
// E02-NEXT: </member>
// E02-NEXT: <member name="M:f9" decl="true" source="{{.*}}e02.cpp" line="17">
// E02-NEXT: <a>AB</a>
// E02-NEXT: </member>
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f10'. -->
// E02-NEXT: <member name="M:f11" decl="true" source="{{.*}}e02.cpp" line="22">
// E02-NEXT: <summary>
// E02-NEXT: a<br/>b
// E02-NEXT: </summary>
// E02-NEXT: </member>
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f12'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f13'. -->
// E02-NEXT: <member name="M:f14" decl="true" source="{{.*}}e02.cpp" line="30">
// E02-NEXT: <b/>
// E02-NEXT: </member>
// E02-NEXT: <member name="M:f15" decl="true" source="{{.*}}e02.cpp" line="32">
// E02-NEXT: <a:b xmlns:a="u">t</a:b>
// E02-NEXT: </member>
// E02-NEXT: <member name="M:f16(System.Int32)" decl="true" source="{{.*}}e02.cpp" line="34">
// E02-NEXT: <param name="x">p</param>
// E02-NEXT: </member>
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f17'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f18'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f19'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f20'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f21'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f22'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f23'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f24'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f25'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f26'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f27'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f28'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f29'. -->
// E02-NEXT: <!-- Discarding badly formed XML document comment for member 'M:f30'. -->
// E02-NEXT: </members>
// E02-NEXT: </doc>

// G01: <?xml version="1.0"?><doc>
// G01-NEXT: <members>
// G01-NEXT: <member name="T:Base" decl="false" source="{{.*}}g01.cpp" line="1">
// G01-NEXT: <summary>Base</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="M:Base.#ctor" decl="true" source="{{.*}}g01.cpp" line="4">
// G01-NEXT: <summary>ctor</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="M:Base.#ctor(System.Int32,System.SByte!System.Runtime.CompilerServices.IsSignUnspecifiedByte!System.Runtime.CompilerServices.IsConst*)" decl="true" source="{{.*}}g01.cpp" line="6">
// G01-NEXT: <summary>ctor 2</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="M:Base.Dispose" decl="true" source="{{.*}}g01.cpp" line="8">
// G01-NEXT: <summary>dtor</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="M:Base.ov(System.Int32)" decl="true" source="{{.*}}g01.cpp" line="10">
// G01-NEXT: <summary>overload a</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="M:Base.ov(System.Int32!System.Runtime.CompilerServices.IsLong)" decl="true" source="{{.*}}g01.cpp" line="12">
// G01-NEXT: <summary>overload b</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="M:Base.ov(System.UInt64,System.Single*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}g01.cpp" line="14">
// G01-NEXT: <summary>overload c</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="F:Base.count" decl="false" source="{{.*}}g01.cpp" line="16">
// G01-NEXT: <summary>static field</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="T:Base.Color" decl="false" source="{{.*}}g01.cpp" line="18">
// G01-NEXT: <summary>nested enum</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="F:Red" decl="false" source="{{.*}}g01.cpp" line="20">
// G01-NEXT: <summary>red</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="M:Base.color" decl="true" source="{{.*}}g01.cpp" line="24">
// G01-NEXT: <summary>uses nested</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="F:Base.d" decl="false" source="{{.*}}g01.cpp" line="27">
// G01-NEXT: <summary>protected field</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="T:Derived" decl="false" source="{{.*}}g01.cpp" line="30">
// G01-NEXT: <summary>Derived</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="M:Derived.Dispose" decl="true" source="{{.*}}g01.cpp" line="32">
// G01-NEXT: <summary>override</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="M:Derived.take(Base*!System.Runtime.CompilerServices.IsImplicitlyDereferenced,Base*,Base!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsConst*)" decl="true" source="{{.*}}g01.cpp" line="34">
// G01-NEXT: <summary>takes base</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="M:Base.#ctor" decl="false" source="{{.*}}g01.cpp" line="39">
// G01-NEXT: <summary>out of line ctor</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="M:Base.ov(System.Int32)" decl="false" source="{{.*}}g01.cpp" line="41">
// G01-NEXT: <summary>out of line ov</summary>
// G01-NEXT: </member>
// G01-NEXT: <member name="M:g1" decl="true" source="{{.*}}g01.cpp" line="43">
// G01-NEXT: <summary>see crefs</summary>
// G01-NEXT: <see cref="T:Base"/> <see cref="M:Base.ov(System.Int32)"/> <see cref="F:Base.count"/> <see cref="T:Base.Color"/> <see cref="F:Red"/> <see cref="M:Derived.take(Base*!System.Runtime.CompilerServices.IsImplicitlyDereferenced,Base*,Base!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsConst*)"/> <see cref="F:Base.d"/>
// G01-NEXT: </member>
// G01-NEXT: </members>
// G01-NEXT: </doc>

// G02: <?xml version="1.0"?><doc>
// G02-NEXT: <members>
// G02-NEXT: <member name="M:outer.fo(System.Int32)" decl="true" source="{{.*}}g02.cpp" line="2">
// G02-NEXT: <summary>in outer</summary>
// G02-NEXT: </member>
// G02-NEXT: <member name="T:outer.inner.In" decl="false" source="{{.*}}g02.cpp" line="5">
// G02-NEXT: <summary>in inner</summary>
// G02-NEXT: </member>
// G02-NEXT: <member name="M:outer.inner.In.m" decl="true" source="{{.*}}g02.cpp" line="7">
// G02-NEXT: <summary>m</summary>
// G02-NEXT: </member>
// G02-NEXT: <member name="M:outer.inner.fi" decl="true" source="{{.*}}g02.cpp" line="10">
// G02-NEXT: <summary>unqualified cref inside</summary>
// G02-NEXT: <see cref="T:outer.inner.In"/> <see cref="M:outer.fo(System.Int32)"/> <see cref="M:outer.inner.In.m"/> <see cref="M:outer.fo(System.Int32)"/>
// G02-NEXT: </member>
// G02-NEXT: <member name="D:outer.InAlias" decl="false" source="{{.*}}g02.cpp" line="14">
// G02-NEXT: <summary>typedef in ns</summary>
// G02-NEXT: </member>
// G02-NEXT: <member name="M:outer.ta(outer.inner.In,outer.inner.In*)" decl="true" source="{{.*}}g02.cpp" line="16">
// G02-NEXT: <summary>takes alias</summary>
// G02-NEXT: </member>
// G02-NEXT: <member name="F:outer.inner.reopened" decl="false" source="{{.*}}g02.cpp" line="20">
// G02-NEXT: <summary>reopened c++17</summary>
// G02-NEXT: </member>
// G02-NEXT: <member name="M:gu(outer.inner.In,outer.inner.In*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}g02.cpp" line="23">
// G02-NEXT: <summary>global uses</summary>
// G02-NEXT: <see cref="N:outer"/> <see cref="N:outer.inner"/> <see cref="D:outer.InAlias"/> <see cref="M:outer.fo(System.Int32)"/>
// G02-NEXT: </member>
// G02-NEXT: </members>
// G02-NEXT: </doc>

// G03: <?xml version="1.0"?><doc>
// G03-NEXT: <members>
// G03-NEXT: <member name="T:Box{System.Boolean}" decl="false" source="{{.*}}g03.cpp" line="3">
// G03-NEXT: <summary>explicit spec</summary>
// G03-NEXT: <summary>member of spec</summary>
// G03-NEXT: <summary>field of spec</summary>
// G03-NEXT: </member>
// G03-NEXT: <member name="M:use1" decl="false" source="{{.*}}g03.cpp" line="10">
// G03-NEXT: <summary>instantiated by use</summary>
// G03-NEXT: </member>
// G03-NEXT: <member name="M:p1(Box&lt;System.Int32!System.Runtime.CompilerServices.IsLong&gt;*!System.Runtime.CompilerServices.IsImplicitlyDereferenced,Box&lt;System.Int16&gt;*,Pair&lt;System.Int32,Box{System.Boolean}&gt;*,Pair&lt;System.SByte!System.Runtime.CompilerServices.IsSignUnspecifiedByte,System.Double&gt;*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}g03.cpp" line="12">
// G03-NEXT: <summary>params</summary>
// G03-NEXT: </member>
// G03-NEXT: <member name="T:Box&lt;System.Single&gt;" decl="true" source="{{.*}}g03.cpp" line="14">
// G03-NEXT: <summary>explicit instantiation</summary>
// G03-NEXT: </member>
// G03-NEXT: <member name="M:p2(Box&lt;System.Single&gt;,Box&lt;System.UInt32&gt;*)" decl="true" source="{{.*}}g03.cpp" line="16">
// G03-NEXT: <summary>after instantiation</summary>
// G03-NEXT: </member>
// G03-NEXT: <member name="D:IntBox" decl="false" source="{{.*}}g03.cpp" line="18">
// G03-NEXT: <summary>typedef of spec</summary>
// G03-NEXT: </member>
// G03-NEXT: <member name="M:p3(Box&lt;System.Int32&gt;*)" decl="true" source="{{.*}}g03.cpp" line="20">
// G03-NEXT: <summary>uses typedef</summary>
// G03-NEXT: </member>
// G03-NEXT: <member name="T:EA" decl="false" source="{{.*}}g03.cpp" line="22">
// G03-NEXT: <summary>enum arg</summary>
// G03-NEXT: </member>
// G03-NEXT: <member name="M:p4(ET&lt;ea1&gt;*)" decl="true" source="{{.*}}g03.cpp" line="25">
// G03-NEXT: <summary>enum nontype</summary>
// G03-NEXT: </member>
// G03-NEXT: <member name="M:p5(BT&lt;true&gt;*,BT&lt;false&gt;*)" decl="true" source="{{.*}}g03.cpp" line="28">
// G03-NEXT: <summary>bool nontype</summary>
// G03-NEXT: </member>
// G03-NEXT: <member name="M:p6(IT&lt;0xff&gt;*,IT&lt;0xffffffffffffffff&gt;*,IT&lt;0x1000&gt;*)" decl="true" source="{{.*}}g03.cpp" line="31">
// G03-NEXT: <summary>large</summary>
// G03-NEXT: </member>
// G03-NEXT: <member name="M:p7(EX&lt;EN.EE::x1&gt;*)" decl="true" source="{{.*}}g03.cpp" line="35">
// G03-NEXT: <summary>qualified enum nontype</summary>
// G03-NEXT: </member>
// G03-NEXT: </members>
// G03-NEXT: </doc>

// G04: <?xml version="1.0"?><doc>
// G04-NEXT: <members>
// G04-NEXT: <member name="M:m1" decl="true" source="{{.*}}g04.cpp" line="1">
// G04-NEXT: <summary>first block</summary>
// G04-NEXT: <remarks>second block</remarks>
// G04-NEXT: </member>
// G04-NEXT: <member name="M:m2" decl="true" source="{{.*}}g04.cpp" line="5">
// G04-NEXT: <summary>block</summary> 
// G04-NEXT: <remarks>then line</remarks>
// G04-NEXT: </member>
// G04-NEXT: <member name="M:m3" decl="true" source="{{.*}}g04.cpp" line="8">
// G04-NEXT: <summary>no stars</summary>
// G04-NEXT:    indented
// G04-NOT: {{[^[:space:]]}}
// G04: </member>
// G04-NEXT: <member name="M:m4" decl="true" source="{{.*}}g04.cpp" line="13">
// G04-NEXT:  <summary>star after spaces</summary>
// G04-NEXT: no space after star
// G04-NOT: {{[^[:space:]]}}
// G04-NOT: {{[^[:space:]]}}
// G04: </member>
// G04-NEXT: <member name="M:m5" decl="true" source="{{.*}}g04.cpp" line="19">
// G04-NEXT: one line 
// G04-NEXT: </member>
// G04-NEXT: <member name="M:m6" decl="true" source="{{.*}}g04.cpp" line="20">
// G04-NEXT: <summary>macro</summary>
// G04-NEXT: </member>
// G04-NEXT: <member name="M:m7" decl="true" source="{{.*}}g04.cpp" line="23">
// G04-NEXT: <summary>before ifdef</summary>
// G04-NEXT: </member>
// G04-NEXT: <member name="T:UU" decl="false" source="{{.*}}g04.cpp" line="32">
// G04-NEXT: <summary>union</summary>
// G04-NEXT: </member>
// G04-NEXT: <member name="M:m8" decl="true" source="{{.*}}g04.cpp" line="34">
// G04-NOT: {{[^[:space:]]}}
// G04: </member>
// G04-NEXT: <member name="M:m9" decl="true" source="{{.*}}g04.cpp" line="36">
// G04-NEXT: <summary>unicode ☺</summary>
// G04-NEXT: </member>
// G04-NEXT: </members>
// G04-NEXT: </doc>

// G05: <?xml version="1.0"?><doc>
// G05-NEXT: <members>
// G05-NEXT: <member name="T:C" decl="false" source="{{.*}}g05.cpp" line="2">
// G05-NEXT: <summary>conv</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:C.op_Implicit~System.Int32*" decl="true" source="{{.*}}g05.cpp" line="4">
// G05-NEXT: <summary>to ptr</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:C.op_Implicit~V!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced" decl="true" source="{{.*}}g05.cpp" line="6">
// G05-NEXT: <summary>to ref</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="P:C.prop" decl="false" source="{{.*}}g05.cpp" line="8">
// G05-NEXT: <summary>prop</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:C.op_FunctionCall" decl="true" source="{{.*}}g05.cpp" line="11">
// G05-NEXT: <summary>call op</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:C.op_Subscript(System.UInt64)" decl="true" source="{{.*}}g05.cpp" line="13">
// G05-NEXT: <summary>subscript</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:C.new(System.UInt64,System.Void*)" decl="true" source="{{.*}}g05.cpp" line="15">
// G05-NEXT: <summary>member new placement</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="F:C.arr" decl="false" source="{{.*}}g05.cpp" line="17">
// G05-NEXT: <summary>array member</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="F:C.fp" decl="false" source="{{.*}}g05.cpp" line="19">
// G05-NEXT: <summary>fn ptr member</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:C.mp( C::*(System.Int32),System.Double C::*)" decl="true" source="{{.*}}g05.cpp" line="21">
// G05-NEXT: <summary>method ptr param</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:op_Equality(C!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced,C!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}g05.cpp" line="24">
// G05-NEXT: <summary>free ops</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:op_LeftShift(C*!System.Runtime.CompilerServices.IsImplicitlyDereferenced,System.SByte!System.Runtime.CompilerServices.IsSignUnspecifiedByte!System.Runtime.CompilerServices.IsConst*)" decl="true" source="{{.*}}g05.cpp" line="26">
// G05-NEXT: <summary>stream</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:op_UnaryNegation(C!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}g05.cpp" line="28">
// G05-NEXT: <summary>unary minus free</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:op_PointerDereference(C!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}g05.cpp" line="30">
// G05-NEXT: <summary>deref free</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:aa(System.Int32((*)[N3])[N4],System.Int32!System.Runtime.CompilerServices.IsConst(*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)[N2])" decl="true" source="{{.*}}g05.cpp" line="32">
// G05-NEXT: <summary>array of arrays</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:vc(System.Int32|System.Runtime.CompilerServices.IsVolatile!System.Runtime.CompilerServices.IsConst*,System.SByte!System.Runtime.CompilerServices.IsSignUnspecifiedByte|System.Runtime.CompilerServices.IsVolatile*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)" decl="true" source="{{.*}}g05.cpp" line="34">
// G05-NEXT: <summary>volatile const</summary>
// G05-NEXT: </member>
// G05-NEXT: <member name="M:fr(&amp;(System.Int32),=FUNC:System.Void)" decl="true" source="{{.*}}g05.cpp" line="36">
// G05-NEXT: <summary>fn ref</summary>
// G05-NEXT: </member>
// G05-NEXT: </members>
// G05-NEXT: </doc>

// G06: <?xml version="1.0"?><doc>
// G06-NEXT: <members>
// G06-NEXT: <member name="F:X" decl="false" source="{{.*}}g06.cpp" line="4">
// G06-NEXT: <summary>x</summary>
// G06-NEXT: </member>
// G06-NEXT: <member name="T:N1.E" decl="false" source="{{.*}}g06.cpp" line="2">
// G06-NEXT: <summary>enum in ns</summary>
// G06-NEXT: </member>
// G06-NEXT: <member name="T:N1.S" decl="false" source="{{.*}}g06.cpp" line="7">
// G06-NEXT: <summary>class in ns</summary>
// G06-NEXT: </member>
// G06-NEXT: <member name="T:N1.S.NE" decl="false" source="{{.*}}g06.cpp" line="15">
// G06-NEXT: <summary>nested enum in ns class</summary>
// G06-NEXT: </member>
// G06-NEXT: <member name="F:ne1" decl="false" source="{{.*}}g06.cpp" line="17">
// G06-NEXT: <summary>ne1</summary>
// G06-NEXT: </member>
// G06-NEXT: <member name="M:N1.after(N1.E,N1.S.NE)" decl="true" source="{{.*}}g06.cpp" line="20">
// G06-NEXT: <summary>after</summary>
// G06-NEXT: </member>
// G06-NEXT: <member name="M:crefs" decl="true" source="{{.*}}g06.cpp" line="23">
// G06-NEXT: <see cref="F:X"/> <see cref="F:X"/> <see cref="F:N1.S.&lt;unnamed-tag&gt;.ua"/> <see cref="F:ne1"/>
// G06-NEXT: </member>
// G06-NEXT: <member name="T:T2" decl="false" source="{{.*}}g06.cpp" line="25">
// G06-NEXT: <summary>static member fn def</summary>
// G06-NEXT: </member>
// G06-NEXT: <member name="M:T2.sf" decl="false" source="{{.*}}g06.cpp" line="27">
// G06-NEXT: <summary>out of line sf</summary>
// G06-NEXT: </member>
// G06-NEXT: <member name="M:T2.mf" decl="false" source="{{.*}}g06.cpp" line="29">
// G06-NEXT: <summary>out of line mf</summary>
// G06-NEXT: </member>
// G06-NEXT: </members>
// G06-NEXT: </doc>

// H01: <?xml version="1.0"?><doc>
// H01-NEXT: <members>
// H01-NEXT: <member name="M:g1" decl="true" source="{{.*}}h01.cpp" line="12">
// H01-NEXT: <summary>see <see cref="M:ns.C.#ctor"/> <see cref="M:ns.C.Dispose"/> <see cref="M:ns.C.op_Equality(ns.C!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)"/>
// H01-NEXT: <see cref="M:ns.C.op_AdditionAssignment(System.Int32)"/> <see cref="!:ns::C::operator int"/> <see cref="!:C::C()"/>
// H01-NEXT: <see cref="M:ns.C.f(System.Int32)"/> <see cref="M:ns.C.f(System.Int32)"/> <see cref="M:ns.C.f(System.Double)"/>
// H01-NEXT: <see cref="!:ns::C.f"/> <see cref="!:ns::C::#ctor"/> <see cref="!:M:ns.C.f(System.Int32)"/></summary>
// H01-NEXT: </member>
// H01-NEXT: </members>
// H01-NEXT: </doc>

// H02: <?xml version="1.0"?><doc>
// H02-NEXT: <members>
// H02-NEXT: <member name="M:a1" decl="false" source="{{.*}}h02.cpp" line="1">
// H02-NEXT: <summary>A</summary>
// H02-NEXT: </member>
// H02-NEXT: <member name="M:b1" decl="true" source="{{.*}}h02.cpp" line="8">
// H02-NEXT: <summary>B</summary>
// H02-NEXT: </member>
// H02-NEXT: </members>
// H02-NEXT: </doc>

// H03: <?xml version="1.0"?><doc>
// H03-NEXT: <members>
// H03-NEXT: <member name="M:h1" decl="true" source="{{.*}}q3h.h" line="1">
// H03-NEXT: <summary>header decl</summary>
// H03-NEXT: </member>
// H03-NEXT: <member name="M:after_include" decl="true" source="{{.*}}q3h.h" line="3">
// H03-NEXT: <summary>trailing at end of header</summary>
// H03-NEXT: </member>
// H03-NEXT: <member name="M:m1" decl="true" source="{{.*}}h03.cpp" line="3">
// H03-NEXT: <summary>main</summary>
// H03-NEXT: </member>
// H03-NEXT: </members>
// H03-NEXT: </doc>

// H04: <?xml version="1.0"?><doc>
// H04-NEXT: <members>
// H04-NEXT: <member name="M:m2" decl="true" source="{{.*}}q4h.h" line="1">
// H04-NEXT: <summary>trailing at end of header 2</summary>
// H04-NEXT: <summary>main2</summary>
// H04-NEXT: </member>
// H04-NEXT: </members>
// H04-NEXT: </doc>

// H05: <?xml version="1.0"?><doc>
// H05-NEXT: <members>
// H05-NEXT: <member name="M:q5" decl="true" source="{{.*}}h05.cpp" line="2">
// H05-NEXT: <see cref="M:Base.ov(System.Int32!System.Runtime.CompilerServices.IsLong)"/>
// H05-NEXT: </member>
// H05-NEXT: </members>
// H05-NEXT: </doc>

// H06: <?xml version="1.0"?><doc>
// H06-NEXT: <members>
// H06-NEXT: <member name="M:r1a" decl="true" source="{{.*}}h06.cpp" line="2">
// H06-NEXT: <see cref="M:A.f(System.Int32)"/> <see cref="M:A.g(System.Int32)"/>
// H06-NEXT: </member>
// H06-NEXT: <member name="M:r1b" decl="true" source="{{.*}}h06.cpp" line="4">
// H06-NEXT: <see cref="!:A::f(char)"/> <see cref="M:A.f(System.Double)"/> <see cref="M:A.h(System.Int32,System.Int32)"/> <see cref="!:A::f()"/>
// H06-NEXT: </member>
// H06-NEXT: <member name="M:r1c" decl="true" source="{{.*}}h06.cpp" line="6">
// H06-NEXT: <see cref="M:A.g(System.SByte!System.Runtime.CompilerServices.IsSignUnspecifiedByte)"/>
// H06-NEXT: </member>
// H06-NEXT: <member name="M:r1d" decl="true" source="{{.*}}h06.cpp" line="9">
// H06-NEXT: <see cref="M:D.#ctor(System.Int32)"/>
// H06-NEXT: </member>
// H06-NEXT: <member name="M:r1e" decl="true" source="{{.*}}h06.cpp" line="12">
// H06-NEXT: <see cref="M:E.#ctor(E!System.Runtime.CompilerServices.IsConst*!System.Runtime.CompilerServices.IsImplicitlyDereferenced)"/>
// H06-NEXT: </member>
// H06-NEXT: <member name="M:r1f" decl="true" source="{{.*}}h06.cpp" line="15">
// H06-NEXT: <see cref="M:F.#ctor"/> <see cref="M:F.Dispose"/>
// H06-NEXT: </member>
// H06-NEXT: </members>
// H06-NEXT: </doc>

// H07: <?xml version="1.0"?><doc>
// H07-NEXT: <members>
// H07-NEXT: <member name="M:inh" decl="true" source="{{.*}}h07.cpp" line="1">
// H07-NEXT: <summary>before include</summary>
// H07-NEXT: </member>
// H07-NEXT: </members>
// H07-NEXT: </doc>

// H08: <?xml version="1.0"?><doc>
// H08-NEXT: <members>
// H08-NEXT: <member name="F:outer.L.m" decl="false" source="{{.*}}h08.cpp" line="3">
// H08-NEXT: <summary>local member</summary>
// H08-NEXT: </member>
// H08-NEXT: <member name="M:r3" decl="true" source="{{.*}}h08.cpp" line="12">
// H08-NEXT: <summary>top</summary>
// H08-NEXT: </member>
// H08-NEXT: </members>
// H08-NEXT: </doc>

// H09: <?xml version="1.0"?><doc>
// H09-NEXT: <members>
// H09-NEXT: <member name="F:o3.L3.k" decl="false" source="{{.*}}h09.cpp" line="19">
// H09-NEXT: <summary>after member body</summary>
// H09-NEXT: </member>
// H09-NEXT: <member name="F:S.q" decl="false" source="{{.*}}h09.cpp" line="27">
// H09-NEXT: <summary>member after</summary>
// H09-NEXT: </member>
// H09-NEXT: <member name="M:o6" decl="true" source="{{.*}}h09.cpp" line="41">
// H09-NEXT: <summary>next</summary>
// H09-NEXT: </member>
// H09-NEXT: </members>
// H09-NEXT: </doc>

// H10: <?xml version="1.0"?><doc>
// H10-NEXT: <members>
// H10-NEXT: <member name="M:z" decl="true" source="{{.*}}h10.cpp" line="40">
// H10-NEXT: <summary>next</summary>
// H10-NEXT: </member>
// H10-NEXT: </members>
// H10-NEXT: </doc>

// H11: <?xml version="1.0"?><doc>
// H11-NEXT: <members>
// H11-NEXT: <member name="M:zz" decl="true" source="{{.*}}h11.cpp" line="82">
// H11-NEXT: <a>next</a>
// H11-NEXT: </member>
// H11-NEXT: </members>
// H11-NEXT: </doc>

// H12: <?xml version="1.0"?><doc>
// H12-NEXT: <members>
// H12-NEXT: <member name="M:zz" decl="true" source="{{.*}}h12.cpp" line="21">
// H12-NEXT: <a>next</a>
// H12-NEXT: </member>
// H12-NEXT: </members>
// H12-NEXT: </doc>

// H13: <?xml version="1.0"?><doc>
// H13-NEXT: <members>
// H13-NEXT: <member name="F:S.scm" decl="false" source="{{.*}}h13.cpp" line="2">
// H13-NEXT: <summary>scm</summary>
// H13-NEXT: </member>
// H13-NEXT: <member name="F:S.m" decl="false" source="{{.*}}h13.cpp" line="4">
// H13-NEXT: <summary>m</summary>
// H13-NEXT: </member>
// H13-NEXT: <member name="F:e" decl="false" source="{{.*}}h13.cpp" line="20">
// H13-NEXT: <summary>end</summary>
// H13-NEXT: </member>
// H13-NEXT: </members>
// H13-NEXT: </doc>

// H14: <?xml version="1.0"?><doc>
// H14-NEXT: <members>
// H14-NEXT: <member name="F:T.sk" decl="false" source="{{.*}}h14.cpp" line="3">
// H14-NEXT: <summary>sk</summary>
// H14-NEXT: </member>
// H14-NEXT: <member name="F:T.fm" decl="false" source="{{.*}}h14.cpp" line="5">
// H14-NEXT: <summary>fm</summary>
// H14-NEXT: </member>
// H14-NEXT: <member name="F:p" decl="false" source="{{.*}}h14.cpp" line="8">
// H14-NEXT: <summary>p</summary>
// H14-NEXT: </member>
// H14-NEXT: <member name="F:ec" decl="false" source="{{.*}}h14.cpp" line="14">
// H14-NEXT: <summary>ec</summary>
// H14-NEXT: </member>
// H14-NEXT: <member name="F:vc" decl="false" source="{{.*}}h14.cpp" line="18">
// H14-NEXT: <summary>vc</summary>
// H14-NEXT: </member>
// H14-NEXT: <member name="F:e" decl="false" source="{{.*}}h14.cpp" line="22">
// H14-NEXT: <summary>end</summary>
// H14-NEXT: </member>
// H14-NEXT: </members>
// H14-NEXT: </doc>

// H15: <?xml version="1.0"?><doc>
// H15-NEXT: <members>
// H15-NEXT: <member name="F:n1" decl="false" source="{{.*}}h15.cpp" line="5">
// H15-NEXT: <summary>next</summary>
// H15-NEXT: </member>
// H15-NEXT: <member name="F:n2" decl="false" source="{{.*}}h15.cpp" line="12">
// H15-NEXT: <summary>next2</summary>
// H15-NEXT: </member>
// H15-NEXT: </members>
// H15-NEXT: </doc>

// H16: <?xml version="1.0"?><doc>
// H16-NEXT: <members>
// H16-NEXT: <member name="F:g2" decl="false" source="{{.*}}h16.cpp" line="3">
// H16-NEXT: <summary>plain var</summary>
// H16-NEXT: </member>
// H16-NEXT: <member name="F:g3" decl="false" source="{{.*}}h16.cpp" line="5">
// H16-NEXT: <summary>g3</summary>
// H16-NEXT: </member>
// H16-NEXT: <member name="F:g1" decl="false" source="{{.*}}h16.cpp" line="9">
// H16-NEXT: <summary>after</summary>
// H16-NEXT: </member>
// H16-NEXT: </members>
// H16-NEXT: </doc>

//--- d01.cpp
/// <summary>types</summary>
void t1(bool a, char b, signed char c, unsigned char d, short e, unsigned short f, int g, unsigned h, long i, unsigned long j, long long k, unsigned long long l, float m, double n, long double o, wchar_t p);
/// <summary>more types</summary>
void t2(char16_t a, char32_t b, void *d, const void *e, volatile int *f, int **g, int (&h)[3], int i[4], int &&j, const int &k);
/// <summary>fn ptr</summary>
void t3(int (*fp)(int, char), void (*vp)(), int (*arr)[5]);
struct S { int a; void mf(int); };
/// <summary>member ptrs</summary>
void t4(int S::*pm, void (S::*pmf)(int), S s, S *ps, const S &rs);
enum En { A }; enum class Ec : short { B };
/// <summary>enums</summary>
void t5(En e, Ec c);
/// <summary>no params</summary>
int t6();
/// <summary>void params</summary>
int t7(void);
/// <summary>variadic</summary>
int t8(int, ...);
/// <summary>nullptr_t and auto ret</summary>
auto t9(decltype(nullptr) n) -> int;
/// <summary>int128 and size_t</summary>
void t10(__int64 a, unsigned __int64 b, __int8 c, __int16 d, __int32 e);
// expected-no-diagnostics
//--- d02.cpp
/// <summary>Ops</summary>
struct O {
  /// <summary>a</summary>
  O &operator=(const O &);
  /// <summary>b</summary>
  bool operator==(const O &) const;
  /// <summary>c</summary>
  bool operator!=(const O &) const;
  /// <summary>d</summary>
  bool operator<(const O &) const;
  /// <summary>e</summary>
  bool operator>(const O &) const;
  /// <summary>f</summary>
  bool operator<=(const O &) const;
  /// <summary>g</summary>
  bool operator>=(const O &) const;
  /// <summary>h</summary>
  O operator-(const O &) const;
  /// <summary>i</summary>
  O operator-() const;
  /// <summary>j</summary>
  O operator*(int) const;
  /// <summary>k</summary>
  O operator/(int) const;
  /// <summary>l</summary>
  O operator%(int) const;
  /// <summary>m</summary>
  O &operator++();
  /// <summary>n</summary>
  O operator++(int);
  /// <summary>o</summary>
  O &operator--();
  /// <summary>p</summary>
  int operator[](int) const;
  /// <summary>q</summary>
  int operator()(int, int);
  /// <summary>r</summary>
  operator int() const;
  /// <summary>s</summary>
  explicit operator bool() const;
  /// <summary>t</summary>
  O &operator+=(const O &);
  /// <summary>u</summary>
  O &operator<<=(int);
  /// <summary>v</summary>
  O operator<<(int) const;
  /// <summary>w</summary>
  O operator>>(int) const;
  /// <summary>x</summary>
  bool operator!() const;
  /// <summary>y</summary>
  O operator~() const;
  /// <summary>z</summary>
  O operator&(const O &) const;
  /// <summary>z1</summary>
  O operator|(const O &) const;
  /// <summary>z2</summary>
  O operator^(const O &) const;
  /// <summary>z3</summary>
  bool operator&&(const O &) const;
  /// <summary>z4</summary>
  bool operator||(const O &) const;
  /// <summary>z5</summary>
  O *operator->();
  /// <summary>z6</summary>
  O &operator*();
  /// <summary>z7</summary>
  O *operator&();
  /// <summary>z8</summary>
  O operator,(int);
  /// <summary>z9</summary>
  void *operator new(decltype(sizeof 0));
  /// <summary>z10</summary>
  void operator delete(void *);
  /// <summary>z11</summary>
  void *operator new[](decltype(sizeof 0));
  /// <summary>z12</summary>
  void operator delete[](void *);
  /// <summary>z13</summary>
  O &operator-=(const O &);
  /// <summary>z14</summary>
  O &operator*=(const O &);
  /// <summary>z15</summary>
  O &operator/=(const O &);
  /// <summary>z16</summary>
  O &operator%=(const O &);
  /// <summary>z17</summary>
  O &operator&=(const O &);
  /// <summary>z18</summary>
  O &operator|=(const O &);
  /// <summary>z19</summary>
  O &operator^=(const O &);
  /// <summary>z20</summary>
  O &operator>>=(int);
  /// <summary>z21</summary>
  O operator->*(int);
  /// <summary>z22</summary>
  O operator+() const;
  /// <summary>z23</summary>
  O &operator=(O &&);
};
/// <summary>free op</summary>
O operator+(const O &, const O &);
/// <summary>spaceship-free</summary>
bool operator<(int, const O &);
// expected-no-diagnostics
//--- d03.cpp
namespace A {
/// <summary>nested ns</summary>
namespace B { /// <summary>x</summary>
  int x; }
inline namespace V1 {
  /// <summary>inline ns fn</summary>
  void inl();
}
}
namespace {
  /// <summary>anon ns fn</summary>
  void anonfn() {}
}
namespace A { namespace B { namespace C {
  /// <summary>c++17 ns</summary>
  struct D { }; }}
}
/// <summary>uses</summary>
void use(A::B::C::D d, A::B::C::D *p);
extern "C" {
/// <summary>extern C</summary>
int cfn(int);
}
static int sfn(int) { return 0; }
/// <summary>static fn</summary>
static int sfn2(int) { return 0; }
// expected-warning@2 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@11 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- d04.cpp
/// <summary>Outer</summary>
class Outer {
public:
  /// <summary>In1</summary>
  class In1 {
  public:
    /// <summary>In2</summary>
    struct In2 {
      /// <summary>deep</summary>
      void deep(In2 *, Outer::In1 &);
    };
    /// <summary>enum in class</summary>
    enum K { K1, K2 };
    /// <summary>typedef</summary>
    typedef int TT;
    /// <summary>using</summary>
    using UU = double;
  };
  /// <summary>static method</summary>
  static void sm(In1::K k, In1::TT t, In1::UU u);
  /// <summary>virtual</summary>
  virtual int vm();
  /// <summary>pure</summary>
  virtual int pv() = 0;
  /// <summary>union</summary>
  union U { int a; float b; };
  /// <summary>member union field</summary>
  U uf;
  /// <summary>bitfield</summary>
  int bf : 3;
  /// <summary>const static</summary>
  static const int csm = 5;
  /// <summary>defined inline</summary>
  int inl() { return 1; }
private:
  /// <summary>private</summary>
  int priv;
};
/// <summary>out of line def</summary>
int Outer::vm() { return 0; }
// expected-warning@16 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- d05.cpp
/// <summary>template fn</summary>
template <class T> T tf(T a) { return a; }
/// <summary>class template</summary>
template <class T> struct TS {
  /// <summary>member of template</summary>
  T v;
  /// <summary>method of template</summary>
  void m(T);
};
/// <summary>explicit specialization</summary>
template <> struct TS<int> { int w; };
/// <summary>uses template</summary>
void ut(TS<int> a, TS<double> *b, TS<TS<char> > c);
/// <summary>instantiation used</summary>
inline int ui() { return tf(3); }
/// <summary>non-template member of non-template using template param</summary>
struct Q { /// <summary>tmpl member fn</summary>
  template <class U> void tm(U); };
/// <summary>alias template</summary>
template <class T> using AT = TS<T>;
/// <summary>variable template</summary>
template <class T> T vt = T();
// expected-warning@1 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@3 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@19 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@21 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- d06.cpp
///<summary>no space</summary>
void a1();
///   <summary>three spaces</summary>
void a2();
    /// <summary>indented</summary>
    void a3();
/// <summary>
/// multi line
/// </summary>
/// <remarks>r</remarks>
void a4();
/**
 * <summary>star block</summary>
 */
void a5();
/** <summary>one</summary>
    <remarks>two</remarks> */
void a6();
/*! <summary>qt style</summary> */
void a7();
//! <summary>qt line</summary>
void a8();
/// <summary>blank line between</summary>

void a9();
/// <summary>comment then plain</summary>
// plain
void a10();
void a11(); ///< <summary>trailing</summary>
void a12(); /// <summary>trailing triple</summary>
/// <summary>two decls</summary>
void a13(), a14();
/// <summary>var two</summary>
int v1, v2;
/// plain text no tags
void a15();
////  four slashes
void a16();
/// <summary>tab	inside</summary>
void a17();
/// &lt;escaped&gt; &amp; "quotes" 'apos'
void a18();
// expected-no-diagnostics
//--- d07.cpp
/// <summary>unclosed
void b1();
/// <summary>mismatch</remarks>
void b2();
/// <summary>amp & bare</summary>
void b3();
/// <summary>lt < bare</summary>
void b4();
/// <param name="zz">no such param</param>
void b5(int a);
/// <param>no name</param>
void b6(int a);
/// <summary>ok</summary>
void b7();
/// <a><b></a></b>
void b8();
/// text only
void b9();
/// <summary>x</summary>
/// <summary>dup</summary>
void b10();
/// <unknowntag>u</unknowntag>
void b11();
/// <param name="a">a</param>
/// <param name="a">a again</param>
void b12(int a);
/// <typeparam name="T">t</typeparam>
void b13();
/// <see cref="b7"/>
void b14();
/// <see cref="nosuch"/>
void b15();
// expected-warning@1 {{XML document comment applied to 'b1': badly-formed XML: The following tags were not closed: summary.}}
// expected-warning@3 {{XML document comment applied to 'b2': badly-formed XML: End tag 'remarks' does not match the start tag 'summary'.}}
// expected-warning@5 {{XML document comment applied to 'b3': badly-formed XML: Whitespace is not allowed at this location.}}
// expected-warning@7 {{XML document comment applied to 'b4': badly-formed XML: Whitespace is not allowed at this location.}}
// expected-warning@15 {{XML document comment applied to 'b8': badly-formed XML: End tag 'a' does not match the start tag 'b'.}}
// expected-warning@31 {{XML document comment applied to 'b15': reference to unknown symbol 'nosuch'.}}
//--- d08.cpp
/// <summary>enum E</summary>
enum E {
  /// <summary>e1</summary>
  E1,
  /// <summary>e2</summary>
  E2 = 5
};
/// <summary>scoped enum</summary>
enum class SE : unsigned char {
  /// <summary>s1</summary>
  S1
};
/// <summary>forward class</summary>
class Fwd;
/// <summary>extern var</summary>
extern int ev;
/// <summary>global typedef</summary>
typedef unsigned long long ULL;
/// <summary>struct with member template</summary>
struct MT {
  /// <summary>member template</summary>
  template <class U> void tm(U);
  /// <summary>friend fn</summary>
  friend void fr(MT &);
  /// <summary>static method</summary>
  static int st(int = 3);
  /// <summary>ref qualified</summary>
  void rq() &&;
  /// <summary>noexcept</summary>
  void ne() noexcept;
  /// <summary>deleted</summary>
  MT(const MT &) = delete;
  /// <summary>defaulted</summary>
  MT() = default;
  /// <summary>explicit ctor</summary>
  explicit MT(int);
};
/// <summary>fn with local</summary>
int loc() {
  /// <summary>local var</summary>
  int l = 1;
  /// <summary>local struct</summary>
  struct L { int q; };
  return l;
}
template <class T, int N> struct TS2 { T a[N]; };
template <> struct TS2<char, 3> { };
/// <summary>tmpl args</summary>
void ta(TS2<char, 3> a, TS2<int, 7> *b, TS2<E, 1> *c);
/// <summary>defined struct with comment</summary>
struct Def { int x; } defvar;
/// <summary>c array global</summary>
int garr[10];
/// <summary>fn returning ptr</summary>
const char *rp(const wchar_t *w, unsigned short const *u);
/// <summary>const ptr</summary>
void cp(int *const p, const int *const q);
/// <summary>lambda var</summary>
auto lam = [](int) { return 1; };
/// <summary>constexpr var</summary>
constexpr int cv = 3;
/// <summary>static global</summary>
static int sg;
/// <summary>struct S2</summary>
struct S2;
/// <summary>struct S2 def</summary>
struct S2 { };
// expected-warning@21 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@40 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@58 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@60 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- d09.cpp
/// <a><b>
void c1();
/// &abc text
void c2();
/// <1x/>
void c3();
/// <a b=c/>
void c4();
/// <a b="1" b="2"/>
void c5();
/// </a>
void c6();
/// <a>x</a><b>
void c7();
/// &amp;&lt;&#65;&#x42;&quot;&apos;&nbsp;
void c8();
/// <a/>
/// <!-- c -->
/// <![CDATA[ <x> ]]>
void c9();
/// <a>&
/// </a>
void c10();
/// <summary>x</summary> <
void c11();
/// <?pi x?>
void c12();
namespace N { struct K { void kk(int); int kf; }; void nf(); }
/// <see cref="N::K"/> <see cref="N::K::kk"/> <see cref="N::nf"/> <see cref="N.K"/> <see cref="T:N.K"/> <seealso cref="c1"/> <see cref="N::K::kf"/> <see cref="int"/>
void c13();
/// <para>x</para><param name="p">p</param><exception cref="N::K">e</exception><permission cref="c1">x</permission>
void c14(int p);
// expected-warning@1 {{XML document comment applied to 'c1': badly-formed XML: The following tags were not closed: a, b.}}
// expected-warning@3 {{XML document comment applied to 'c2': badly-formed XML: A semi colon character was expected.}}
// expected-warning@5 {{XML document comment applied to 'c3': badly-formed XML: A name was started with an invalid character.}}
// expected-warning@7 {{XML document comment applied to 'c4': badly-formed XML: A string literal was expected, but no opening quote character was found.}}
// expected-warning@9 {{XML document comment applied to 'c5': badly-formed XML: Duplicate attribute.}}
// expected-warning@11 {{XML document comment applied to 'c6': badly-formed XML: End tag was not expected at this location.}}
// expected-warning@13 {{XML document comment applied to 'c7': badly-formed XML: Only one top level element is allowed in an XML document.}}
// expected-warning@15 {{XML document comment applied to 'c8': badly-formed XML: Invalid at the top level of the document.}}
// expected-warning@17 {{XML document comment applied to 'c9': badly-formed XML: A CDATA section was not closed.}}
// expected-warning@21 {{XML document comment applied to 'c10': badly-formed XML: Whitespace is not allowed at this location.}}
// expected-warning@24 {{XML document comment applied to 'c11': badly-formed XML: Whitespace is not allowed at this location.}}
// expected-warning@29 {{XML document comment applied to 'c13': reference to unknown symbol 'N.K'.}}
// expected-warning@29 {{XML document comment applied to 'c13': reference to unknown symbol 'T:N.K'.}}
// expected-warning@29 {{XML document comment applied to 'c13': reference to unknown symbol 'int'.}}
//--- e01.cpp
#include "inc/h1.h"
// (no system header)
/// <see cref="later"/>
void e1();
/// <b>&nbsp;</b>
void e2();
/// <a>x</a><b>y</b>
void e3();
/// <a x='1' y="2">t</a>
void e4();
/// <see cref="hf"/> <see cref="e1()"/> <see cref="ns::f"/> <see cref="ns::C::C"/> <see cref="ns::C::~C"/> <see cref="ns::C::operator=="/>
void e5();
namespace ns { void f(int); void f(double); struct C { C(); ~C(); bool operator==(const C&) const; }; }
/// <summary>later</summary>
void later();
/// <summary>overload 1</summary>
void ov(int);
/// <summary>overload 2</summary>
void ov(double);
/// <see cref="ov"/>
void e6();
/// <a>&lt</a>
void e7();
/// <a>]]></a>
void e8();
/// <a>x</a>
// expected-warning@3 {{XML document comment applied to 'e1': reference to unknown symbol 'later'.}}
// expected-warning@5 {{XML document comment applied to 'e2': badly-formed XML: Reference to undefined entity 'nbsp'.}}
// expected-warning@11 {{XML document comment applied to 'e5': reference to unknown symbol 'ns::f'.}}
// expected-warning@11 {{XML document comment applied to 'e5': reference to unknown symbol 'ns::C::C'.}}
// expected-warning@11 {{XML document comment applied to 'e5': reference to unknown symbol 'ns::C::~C'.}}
// expected-warning@11 {{XML document comment applied to 'e5': reference to unknown symbol 'ns::C::operator=='.}}
// expected-warning@20 {{XML document comment has an ambiguous cross reference:}}
// expected-note@20 {{could be 'void ov(double)'}}
// expected-note@20 {{or       'void ov(int)'}}
// expected-warning@22 {{XML document comment applied to 'e7': badly-formed XML: A semi colon character was expected.}}
//--- e02.cpp
/// x > y and a "q" 'p'
void f1();
/// <a>&#65;&#x42;&quot;&apos;&amp;&lt;&gt;</a>
void f2();
/// <a  x = "1"   y='a&amp;b"c' z="&lt;&apos;" >t</a>
void f3();
/// <a/> <b /> <c></c> <d x="1"/>
void f4();
/// <a><!-- com --><![CDATA[ <x> & ]]></a>
void f5();
/// <?pi   x  ?>
void f6();
/// <a>	tab</a>
void f7();
/// <a x="&#10;&#9;n"/>
void f8();
/// <a>&#x41;&#66;</a>
void f9();
/// <a
/// x="1">t</a  >
void f10();
/// <summary>
/// a<br/>b
/// </summary>
void f11();
/// <a x="1>2"/>
void f12();
/// <!DOCTYPE a>
void f13();
/// <b/>
void f14();
/// <a:b xmlns:a="u">t</a:b>
void f15();
/// <param name='x'>p</param>
void f16(int x);
/// <a>&#0;</a>
void f17();
/// x </a>
void f18();
/// <a></b>
void f19();
/// <a x></a>
void f20();
/// <a x="1" x='2'/>
void f21();
/// <a>&;</a>
void f22();
/// <a>&#xZZ;</a>
void f23();
/// <a>&#;</a>
void f24();
/// <a><</a>
void f25();
/// <a>x<1</a>
void f26();
/// <a>x &</a>
void f27();
/// <a>x &amp</a>
void f28();
/// < a/>
void f29();
/// <a/ >
void f30();
// expected-warning@9 {{XML document comment applied to 'f5': badly-formed XML: A CDATA section was not closed.}}
// expected-warning@19 {{XML document comment applied to 'f10': badly-formed XML: Required white space was missing.}}
// expected-warning@26 {{XML document comment applied to 'f12': badly-formed XML: The character '>' was expected.}}
// expected-warning@28 {{XML document comment applied to 'f13': badly-formed XML: DTD is prohibited.}}
// expected-warning@36 {{XML document comment applied to 'f17': badly-formed XML: Invalid unicode character.}}
// expected-warning@38 {{XML document comment applied to 'f18': badly-formed XML: Invalid at the top level of the document.}}
// expected-warning@40 {{XML document comment applied to 'f19': badly-formed XML: End tag 'b' does not match the start tag 'a'.}}
// expected-warning@42 {{XML document comment applied to 'f20': badly-formed XML: A name contained an invalid character.}}
// expected-warning@44 {{XML document comment applied to 'f21': badly-formed XML: Duplicate attribute.}}
// expected-warning@46 {{XML document comment applied to 'f22': badly-formed XML: A name was started with an invalid character.}}
// expected-warning@48 {{XML document comment applied to 'f23': badly-formed XML: An invalid character was found inside an entity reference.}}
// expected-warning@50 {{XML document comment applied to 'f24': badly-formed XML: Invalid unicode character.}}
// expected-warning@52 {{XML document comment applied to 'f25': badly-formed XML: A name was started with an invalid character.}}
// expected-warning@54 {{XML document comment applied to 'f26': badly-formed XML: A name was started with an invalid character.}}
// expected-warning@56 {{XML document comment applied to 'f27': badly-formed XML: A name was started with an invalid character.}}
// expected-warning@58 {{XML document comment applied to 'f28': badly-formed XML: A semi colon character was expected.}}
// expected-warning@60 {{XML document comment applied to 'f29': badly-formed XML: Whitespace is not allowed at this location.}}
// expected-warning@62 {{XML document comment applied to 'f30': badly-formed XML: Whitespace is not allowed at this location.}}
//--- g01.cpp
/// <summary>Base</summary>
class Base {
public:
  /// <summary>ctor</summary>
  Base();
  /// <summary>ctor 2</summary>
  Base(int a, const char *b);
  /// <summary>dtor</summary>
  virtual ~Base();
  /// <summary>overload a</summary>
  void ov(int);
  /// <summary>overload b</summary>
  void ov(long);
  /// <summary>overload c</summary>
  void ov(unsigned long long, float &);
  /// <summary>static field</summary>
  static int count;
  /// <summary>nested enum</summary>
  enum class Color : int {
    /// <summary>red</summary>
    Red,
    Green
  };
  /// <summary>uses nested</summary>
  Color color() const;
protected:
  /// <summary>protected field</summary>
  double d;
};
/// <summary>Derived</summary>
struct Derived : Base {
  /// <summary>override</summary>
  ~Derived() override;
  /// <summary>takes base</summary>
  void take(Base &, Base *, const Base *const *);
};
/// <summary>out of line static</summary>
int Base::count = 0;
/// <summary>out of line ctor</summary>
Base::Base() : d(0) {}
/// <summary>out of line ov</summary>
void Base::ov(int) {}
/// <summary>see crefs</summary>
/// <see cref="Base"/> <see cref="Base::ov"/> <see cref="Base::count"/> <see cref="Base::Color"/> <see cref="Base::Color::Red"/> <see cref="Derived::take"/> <see cref="Base::d"/>
void g1();
// expected-warning@37 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@43 {{XML document comment has an ambiguous cross reference:}}
// expected-note@43 {{could be 'void Base::ov(unsigned __int64,float &)'}}
// expected-note@43 {{or       'void Base::ov(long)'}}
// expected-note@43 {{or       'void Base::ov(int)'}}
//--- g02.cpp
namespace outer {
/// <summary>in outer</summary>
void fo(int);
namespace inner {
/// <summary>in inner</summary>
struct In {
  /// <summary>m</summary>
  void m();
};
/// <summary>unqualified cref inside</summary>
/// <see cref="In"/> <see cref="fo"/> <see cref="In::m"/> <see cref="outer::fo"/>
void fi();
}
/// <summary>typedef in ns</summary>
typedef inner::In InAlias;
/// <summary>takes alias</summary>
void ta(InAlias, InAlias *);
}
namespace outer::inner {
/// <summary>reopened c++17</summary>
int reopened;
}
/// <summary>global uses</summary>
/// <see cref="outer"/> <see cref="outer::inner"/> <see cref="outer::InAlias"/> <see cref="::outer::fo"/>
void gu(outer::inner::In, outer::InAlias &);
// expected-no-diagnostics
//--- g03.cpp
template <class T> struct Box { T t; void put(T); };
template <class A, class B> struct Pair { A a; B b; };
/// <summary>explicit spec</summary>
template <> struct Box<bool> {
  /// <summary>member of spec</summary>
  void put(bool);
  /// <summary>field of spec</summary>
  int n;
};
/// <summary>instantiated by use</summary>
inline int use1() { Box<long> b; b.t = 1; return (int)b.t; }
/// <summary>params</summary>
void p1(Box<long> &, Box<short> *, Pair<int, Box<bool> > *, Pair<char, double> &);
/// <summary>explicit instantiation</summary>
template struct Box<float>;
/// <summary>after instantiation</summary>
void p2(Box<float>, Box<unsigned> *);
/// <summary>typedef of spec</summary>
typedef Box<int> IntBox;
/// <summary>uses typedef</summary>
void p3(IntBox *);
/// <summary>enum arg</summary>
enum EA { ea1 };
template <EA X> struct ET {};
/// <summary>enum nontype</summary>
void p4(ET<ea1> *);
template <bool X> struct BT {};
/// <summary>bool nontype</summary>
void p5(BT<true> *, BT<false> *);
template <int X> struct IT {};
/// <summary>large</summary>
void p6(IT<255> *, IT<-1> *, IT<4096> *);
namespace EN { enum class EE { x1 }; }
template <EN::EE X> struct EX {};
/// <summary>qualified enum nontype</summary>
void p7(EX<EN::EE::x1> *);
// expected-no-diagnostics
//--- g04.cpp
/// <summary>first block</summary>

/// <remarks>second block</remarks>
void m1();
/** <summary>block</summary> */
/// <remarks>then line</remarks>
void m2();
/**
<summary>no stars</summary>
   indented
*/
void m3();
/**
   * <summary>star after spaces</summary>
   *no space after star
   *
   */
void m4();
/** one line */ void m5();
/// <summary>macro</summary>
#define DECL(n) void n();
DECL(m6)
/// <summary>before ifdef</summary>
#if 0
/// <summary>skipped</summary>
#endif
void m7();
/// <summary>struct then var</summary>
struct { int q; } anonv;
/// <summary>typedef anon</summary>
typedef struct { int r; } TAnon;
/// <summary>union</summary>
union UU { int a; /** <summary>b</summary> */ float b; };
///
void m8();
/// <summary>unicode &#x263A;</summary>
void m9();
// expected-warning@28 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@30 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- g05.cpp
struct V;
/// <summary>conv</summary>
struct C {
  /// <summary>to ptr</summary>
  operator int *() const;
  /// <summary>to ref</summary>
  operator const V &();
  /// <summary>prop</summary>
  __declspec(property(get = getp)) int prop;
  int getp();
  /// <summary>call op</summary>
  void operator()() const;
  /// <summary>subscript</summary>
  int &operator[](decltype(sizeof 0));
  /// <summary>member new placement</summary>
  void *operator new(decltype(sizeof 0), void *);
  /// <summary>array member</summary>
  int arr[4][2];
  /// <summary>fn ptr member</summary>
  int (*fp)(C *, ...);
  /// <summary>method ptr param</summary>
  void mp(int (C::*)(int) const, double C::*);
};
/// <summary>free ops</summary>
bool operator==(const C &, const C &);
/// <summary>stream</summary>
C &operator<<(C &, const char *);
/// <summary>unary minus free</summary>
C operator-(const C &);
/// <summary>deref free</summary>
int operator*(const C &);
/// <summary>array of arrays</summary>
void aa(int (*)[3][4], const int (&)[2]);
/// <summary>volatile const</summary>
void vc(const volatile int *, volatile char &);
/// <summary>fn ref</summary>
void fr(int (&)(int), void (*const)(void));
// expected-no-diagnostics
//--- g06.cpp
namespace N1 {
/// <summary>enum in ns</summary>
enum E {
  /// <summary>x</summary>
  X
};
/// <summary>class in ns</summary>
struct S {
  /// <summary>anon union member</summary>
  union {
    /// <summary>ua</summary>
    int ua;
    float ub;
  };
  /// <summary>nested enum in ns class</summary>
  enum NE { 
    /// <summary>ne1</summary>
    ne1 };
};
/// <summary>after</summary>
void after(E, S::NE);
}
/// <see cref="N1::X"/> <see cref="N1::E::X"/> <see cref="N1::S::ua"/> <see cref="N1::S::ne1"/>
void crefs();
/// <summary>static member fn def</summary>
struct T2 { static void sf(); static int sv; void mf(); };
/// <summary>out of line sf</summary>
void T2::sf() {}
/// <summary>out of line mf</summary>
void T2::mf() {}
// expected-warning@9 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@11 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- h01.cpp
namespace ns {
struct C {
  C();
  ~C();
  bool operator==(const C &) const;
  C &operator+=(int);
  operator int() const;
  void f(int);
  void f(double);
};
}
/// <summary>see <see cref="ns::C::C"/> <see cref="ns::C::~C"/> <see cref="ns::C::operator=="/>
/// <see cref="ns::C::operator+="/> <see cref="ns::C::operator int"/> <see cref="C::C()"/>
/// <see cref="ns::C::f"/> <see cref="ns::C::f(int)"/> <see cref="ns::C::f(double)"/>
/// <see cref="ns::C.f"/> <see cref="ns::C::#ctor"/> <see cref="M:ns.C.f(System.Int32)"/></summary>
void g1();
// expected-warning@12 {{XML document comment has an ambiguous cross reference:}}
// expected-note@12 {{could be 'ns::C::C(const ns::C &)'}}
// expected-note@12 {{or       'ns::C::C(void)'}}
// expected-warning@12 {{XML document comment applied to 'g1': reference to unknown symbol 'ns::C::operator int'.}}
// expected-warning@12 {{XML document comment applied to 'g1': reference to unknown symbol 'C::C()'.}}
// expected-warning@12 {{XML document comment applied to 'g1': reference to unknown symbol 'ns::C.f'.}}
// expected-warning@12 {{XML document comment applied to 'g1': reference to unknown symbol 'ns::C::#ctor'.}}
// expected-warning@12 {{XML document comment applied to 'g1': reference to unknown symbol 'M:ns.C.f(System.Int32)'.}}
//--- h02.cpp
/// <summary>A</summary>
int a1() {
  /// <summary>inside</summary>
  int v = 1;
  /// <summary>inside2</summary>
  return v;
}
/// <summary>B</summary>
int b1();
void c1() {
  /// <summary>dangling in body</summary>
}
int d1();
// expected-warning@3 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@11 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- h03.cpp
#include "q3h.h"
int after_include();
/// <summary>main</summary>
int m1();
// expected-no-diagnostics
//--- h04.cpp
#include "q4h.h"
/// <summary>main2</summary>
int m2();
// expected-no-diagnostics
//--- h05.cpp
struct Base { void ov(long); void ov(unsigned long long, float &); void ov(const char *) const; };
/// <see cref="Base::ov"/>
void q5();
// expected-warning@2 {{XML document comment has an ambiguous cross reference:}}
// expected-note@2 {{could be 'void Base::ov(const char *) const'}}
// expected-note@2 {{or       'void Base::ov(unsigned __int64,float &)'}}
// expected-note@2 {{or       'void Base::ov(long)'}}
//--- h06.cpp
struct A { void f(int); void f(double); void g(int); void g(char); void h(int); void h(int, int); };
/// <see cref="A::f"/> <see cref="A::g"/>
void r1a();
/// <see cref="A::f(char)"/> <see cref="A::f( double )"/> <see cref="A::h(int,int)"/> <see cref="A::f()"/>
void r1b();
/// <see cref="A::g(char)"/>
void r1c();
struct D { D(int); };
/// <see cref="D::D"/>
void r1d();
struct E { E(const E&); E(); };
/// <see cref="E::E"/>
void r1e();
struct F { };
/// <see cref="F::F"/> <see cref="F::~F"/>
void r1f();
// expected-warning@2 {{XML document comment has an ambiguous cross reference:}}
// expected-note@2 {{could be 'void A::f(double)'}}
// expected-note@2 {{or       'void A::f(int)'}}
// expected-warning@4 {{XML document comment applied to 'r1b': reference to unknown symbol 'A::f(char)'.}}
// expected-warning@4 {{XML document comment applied to 'r1b': reference to unknown symbol 'A::f()'.}}
// expected-warning@9 {{XML document comment has an ambiguous cross reference:}}
// expected-note@9 {{could be 'D::D(D &&)'}}
// expected-note@9 {{or       'D::D(const D &)'}}
// expected-note@9 {{or       'D::D(int)'}}
// expected-warning@12 {{XML document comment has an ambiguous cross reference:}}
// expected-note@12 {{could be 'E::E(void)'}}
// expected-note@12 {{or       'E::E(const E &)'}}
// expected-warning@15 {{XML document comment has an ambiguous cross reference:}}
// expected-note@15 {{could be 'F::F(F &&)'}}
// expected-note@15 {{or       'F::F(const F &)'}}
// expected-note@15 {{or       'F::F(void)'}}
//--- h07.cpp
/// <summary>before include</summary>
#include "r2h.h"
int r2();
// expected-no-diagnostics
//--- h08.cpp
void outer() {
  struct L {
    /// <summary>local member</summary>
    int m;
  };
  auto lam = [](int a) {
    /// <summary>in lambda</summary>
    return a;
  };
  /// <summary>last</summary>
}
/// <summary>top</summary>
int r3();
// expected-warning@7 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- h09.cpp
void o1() {
  /// <summary>before local struct</summary>
  struct L1 { int m; void f() {} };
}
void o2() {
  /// <summary>before local var</summary>
  int v = 0;
  struct L2 {
    /// <summary>member fn</summary>
    void f() {}
  };
}
void o3() {
  struct L3 {
    void f() {
      /// <summary>in member body</summary>
      int z;
    }
    /// <summary>after member body</summary>
    int k;
  };
}
struct S {
  void inl() {
    /// <summary>in inline body</summary>
  }
  /// <summary>member after</summary>
  int q;
};
void o4() {
  /// <summary>a</summary>
  int v1;
  {
    /// <summary>b</summary>
    int v2;
  }
}
void o5() {
  /// <summary>trail</summary>
}
/// <summary>next</summary>
int o6();
// expected-warning@2 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@6 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@9 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@16 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@25 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@31 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@34 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@39 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- h10.cpp
void t1() {
  /// <summary>t1a</summary>
  int v;
  /// <summary>t1b</summary>
}
void t3() {
  int v;
  /// <summary>t3b</summary>
}
void t8() {
  auto l = [] {
    /// <summary>t8a</summary>
    return 1;
  };
  /// <summary>t8b</summary>
  int w;
}
void t9() {
  {
    /// <summary>t9a</summary>
  }
  /// <summary>t9b</summary>
}
void t10() {
  struct L { /// <summary>t10m</summary>
    int m; };
  /// <summary>t10b</summary>
}
void t11() {
  /// <summary>t11a</summary>
  int v;
  if (v) {
    /// <summary>t11b</summary>
  }
}
void t12() {
  struct L { void f() {} };
  /// <summary>t12b</summary>
}
/// <summary>next</summary>
int z();
// expected-warning@2 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@4 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@8 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@12 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@20 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@27 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@30 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@33 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@38 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- h11.cpp
void foo();
void u1() {
/// <a>u1a</a>
return;
}
void u2() {
/// <a>u2a</a>
foo();
}
void u3() {
int v;
/// <a>u3a</a>
return;
}
void u4() {
/// <a>u4a</a>
int v = 1;
/// <a>u4b</a>
return;
}
void u5() {
/// <a>u5a</a>
int v;
/// <a>u5b</a>
foo();
}
void u6() {
/// <a>u6a</a>
int v;
/// <a>u6b</a>
foo();
/// <a>u6c</a>
}
void u7() {
auto l = []{ return 1; };
/// <a>u7b</a>
}
void u8() {
auto l = []{
/// <a>u8a</a>
};
/// <a>u8b</a>
}
void u9() {
{}
/// <a>u9b</a>
}
void u10() {
{
/// <a>u10a</a>
}
int w;
}
void u11() {
{
/// <a>u11a</a>
}
/// <a>u11b</a>
int w;
}
void u12() {
foo();
/// <a>u12a</a>
int v;
}
void u13() {
/// <a>u13a</a>
foo();
/// <a>u13b</a>
int v;
}
void u14() {
/// <a>u14a</a>
foo();
/// <a>u14b</a>
}
void u15() {
/// <a>u15a</a>
if (1) {}
/// <a>u15b</a>
}
/// <a>next</a>
int zz();
// expected-warning@3 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@7 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@12 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@16 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@22 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@24 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@28 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@30 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@36 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@40 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@46 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@50 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@56 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@63 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@67 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@73 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@78 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- h12.cpp
void p1() {
  /// <a>p1a</a>
  struct L { int m; };
  /// <a>p1b</a>
  int v;
}
void p2() {
  /// <a>p2a</a>
  enum E { e1 };
  /// <a>p2b</a>
  typedef int T;
  /// <a>p2c</a>
  int w;
}
template <class T> void p3() {
  /// <a>p3a</a>
  int v;
  /// <a>p3b</a>
  v = 1;
}
/// <a>next</a>
int zz();
// expected-warning@2 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@4 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@8 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@10 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@12 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@16 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- h13.cpp
struct S {
/// <summary>scm</summary>
static constexpr int scm = 1;
/// <summary>m</summary>
int m;
};
/// <summary>icv</summary>
inline constexpr int icv = 2;
/// <summary>vt</summary>
template<class T> constexpr int vt = 3;
/// <summary>ns</summary>
namespace N {
/// <summary>ncv</summary>
constexpr int ncv = 4;
/// <summary>cc</summary>
const int cc = 5;
/// <summary>sc</summary>
static constexpr int sc = 6;
}
/// <summary>end</summary>
int e;
// expected-warning@7 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@9 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@11 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@13 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@15 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@17 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- h14.cpp
struct S { int a; };
struct T {
/// <summary>sk</summary>
static const int sk = 1;
/// <summary>fm</summary>
const int fm = 1;
};
/// <summary>p</summary>
const int *p;
/// <summary>q</summary>
int *const q = 0;
/// <summary>s</summary>
const char s[] = "x";
/// <summary>ec</summary>
extern const int ec;
/// <summary>cs</summary>
const S cs{};
/// <summary>vc</summary>
volatile int vc;
/// <summary>ecd</summary>
extern const int ecd = 7;
/// <summary>end</summary>
int e;
// expected-warning@10 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@12 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@16 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@20 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- h15.cpp
void u7() {
auto l = []{ return 1; };
/// <a>u7b</a>
}
/// <summary>next</summary>
int n1;
void u8() {
auto l = []{
/// <a>u8a</a>
};
}
/// <summary>next2</summary>
int n2;
void u9() {
auto l = []{ return 1; };
/// <a>u9b</a>
int x;
}
// expected-warning@3 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@9 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@16 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- h16.cpp
/// <summary>lambda var</summary>
auto lam = [](int) { return 1; };
/// <summary>plain var</summary>
int g2;
/// <summary>g3</summary>
int g3;
/// <summary>cv alone</summary>
constexpr int cv = 3;
/// <summary>after</summary>
int g1;
// expected-warning@1 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
// expected-warning@7 {{XML document comment: cannot be applied:  Discarding XML document comment for invalid target.}}
//--- inc/h1.h
/// <summary>from header</summary>
void hf(int);
//--- q3h.h
/// <summary>header decl</summary>
int h1();
/// <summary>trailing at end of header</summary>
//--- q4h.h
/// <summary>trailing at end of header 2</summary>
//--- r2h.h
int inh();
