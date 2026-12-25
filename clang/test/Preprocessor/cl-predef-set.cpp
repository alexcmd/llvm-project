// CL-PREDEF-SET: without the clang identity (the cl mode default) the
// predefined macros are those of cl 14.51 and __OPENRT__, no others. The lists
// are its /Zc:preprocessor /PD output (default options, /MT). Not here, because
// the feature is missing: _BUILTIN_START_LIFETIME_AS_SUPPORTED and
// _MSVC_CONSTEXPR_CMATH of /std:c++latest; __cpp_deduction_guides is 202207L
// there. /Zc:preprocessor because cl needs it for /PD.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.51 \
// RUN:   /nologo /Zc:preprocessor /TP /std:c++14 /E /clang:-dM -- %s \
// RUN:   | FileCheck %s --check-prefix=CXX14 --match-full-lines
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.51 \
// RUN:   /nologo /Zc:preprocessor /TP /std:c++17 /E /clang:-dM -- %s \
// RUN:   | FileCheck %s --check-prefix=CXX17 --match-full-lines
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.51 \
// RUN:   /nologo /Zc:preprocessor /TP /std:c++20 /E /clang:-dM -- %s \
// RUN:   | FileCheck %s --check-prefix=CXX20 --match-full-lines
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.51 \
// RUN:   /nologo /Zc:preprocessor /TP /std:c++latest /E /clang:-dM -- %s \
// RUN:   | FileCheck %s --check-prefix=LATEST --match-full-lines
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.51 \
// RUN:   /nologo /Zc:preprocessor /TC /E /clang:-dM -- %s \
// RUN:   | FileCheck %s --check-prefix=C --match-full-lines
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.51 \
// RUN:   /nologo /Zc:preprocessor /TC /std:c17 /E /clang:-dM -- %s \
// RUN:   | FileCheck %s --check-prefix=C17 --match-full-lines
// RUN: %clang_cl --target=i686-pc-windows-msvc -fms-compatibility-version=19.51 \
// RUN:   /nologo /Zc:preprocessor /TP /std:c++17 /E /clang:-dM -- %s \
// RUN:   | FileCheck %s --check-prefix=X86 --match-full-lines

// /clang:-fms-clang-identity brings all of clang's macros and values back.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.51 \
// RUN:   /nologo /TP /std:c++20 /clang:-fms-clang-identity /E /clang:-dM -- %s \
// RUN:   | FileCheck %s --check-prefix=IDENTITY --implicit-check-not=__openrt_pp_
// IDENTITY-DAG: #define __SIZE_TYPE__ long long unsigned int
// IDENTITY-DAG: #define __SSE2__ 1
// IDENTITY-DAG: #define __clang__ 1
// IDENTITY-DAG: #define __cpp_consteval 202211L
// IDENTITY-DAG: #define __cpp_modules 1
// IDENTITY-DAG: #define __cpp_pack_indexing 202311L
// IDENTITY-DAG: #define __cpp_static_assert 202306L
// IDENTITY-DAG: #define __x86_64__ 1

// Options that add clang's own macros: none of them shows.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /TP /std:c++17 /O2 /J /fp:fast \
// RUN:   /arch:AVX512 /GR- /E /clang:-dM -- %s | FileCheck %s --check-prefix=OPTS \
// RUN:   --implicit-check-not=__OPTIMIZE --implicit-check-not=__CHAR_UNSIGNED__ \
// RUN:   --implicit-check-not=__FAST_MATH__ --implicit-check-not=__NO_MATH_ERRNO__ \
// RUN:   --implicit-check-not=__SSE --implicit-check-not=__BMI --implicit-check-not=__FMA__ \
// RUN:   --implicit-check-not=RTTI --implicit-check-not=__cpp_rtti
// OPTS-DAG: #define _CHAR_UNSIGNED 1
// OPTS-DAG: #define _M_FP_FAST 1
// OPTS-DAG: #define __AVX512F__ 1

// CXX14-NOT: #define{{.*}}
// CXX14: #define _CONSTEXPR_CHAR_TRAITS_SUPPORTED 1
// CXX14-NEXT: #define _CPPRTTI 1
// CXX14-NEXT: #define _CRT_USE_BUILTIN_OFFSETOF 1
// CXX14-NEXT: #define _HAS_CHAR16_T_LANGUAGE_SUPPORT 1
// CXX14-NEXT: #define _INTEGRAL_MAX_BITS 64
// CXX14-NEXT: #define _IS_ASSIGNABLE_NOCHECK_SUPPORTED 1
// CXX14-NEXT: #define _MSC_BUILD {{[0-9]+}}
// CXX14-NEXT: #define _MSC_EXTENSIONS 1
// CXX14-NEXT: #define _MSC_FULL_VER {{[0-9]+}}
// CXX14-NEXT: #define _MSC_VER {{[0-9]+}}
// CXX14-NEXT: #define _MSVC_CONSTEXPR_ATTRIBUTE 1
// CXX14-NEXT: #define _MSVC_EXECUTION_CHARACTER_SET 1252
// CXX14-NEXT: #define _MSVC_LANG 201402L
// CXX14-NEXT: #define _MSVC_MT 1
// CXX14-NEXT: #define _MSVC_TRADITIONAL 0
// CXX14-NEXT: #define _MSVC_WARNING_LEVEL 1L
// CXX14-NEXT: #define _MT 1
// CXX14-NEXT: #define _M_AMD64 100
// CXX14-NEXT: #define _M_X64 100
// CXX14-NEXT: #define _NATIVE_NULLPTR_SUPPORTED 1
// CXX14-NEXT: #define _NATIVE_WCHAR_T_DEFINED 1
// CXX14-NEXT: #define _WCHAR_T_DEFINED 1
// CXX14-NEXT: #define _WIN32 1
// CXX14-NEXT: #define _WIN64 1
// CXX14-NEXT: #define __BOOL_DEFINED 1
// CXX14-NEXT: #define __OPENRT__ {{[0-9]+}}
// CXX14-NEXT: #define __STDCPP_DEFAULT_NEW_ALIGNMENT__ 16ull
// CXX14-NEXT: #define __STDCPP_THREADS__ 1
// CXX14-NEXT: #define __STDC_HOSTED__ 1
// CXX14-NEXT: #define __cplusplus 199711L
// CXX14-NEXT: #define __cpp_aggregate_nsdmi 201304L
// CXX14-NEXT: #define __cpp_alias_templates 200704L
// CXX14-NEXT: #define __cpp_attributes 200809L
// CXX14-NEXT: #define __cpp_binary_literals 201304L
// CXX14-NEXT: #define __cpp_constexpr 201304L
// CXX14-NEXT: #define __cpp_decltype 200707L
// CXX14-NEXT: #define __cpp_decltype_auto 201304L
// CXX14-NEXT: #define __cpp_delegating_constructors 200604L
// CXX14-NEXT: #define __cpp_enumerator_attributes 201411L
// CXX14-NEXT: #define __cpp_generic_lambdas 201304L
// CXX14-NEXT: #define __cpp_inheriting_constructors 200802L
// CXX14-NEXT: #define __cpp_init_captures 201304L
// CXX14-NEXT: #define __cpp_initializer_lists 200806L
// CXX14-NEXT: #define __cpp_lambdas 200907L
// CXX14-NEXT: #define __cpp_namespace_attributes 201411L
// CXX14-NEXT: #define __cpp_nsdmi 200809L
// CXX14-NEXT: #define __cpp_range_based_for 200907L
// CXX14-NEXT: #define __cpp_raw_strings 200710L
// CXX14-NEXT: #define __cpp_ref_qualifiers 200710L
// CXX14-NEXT: #define __cpp_return_type_deduction 201304L
// CXX14-NEXT: #define __cpp_rtti 199711L
// CXX14-NEXT: #define __cpp_rvalue_references 200610L
// CXX14-NEXT: #define __cpp_sized_deallocation 201309L
// CXX14-NEXT: #define __cpp_static_assert 200410L
// CXX14-NEXT: #define __cpp_threadsafe_static_init 200806L
// CXX14-NEXT: #define __cpp_unicode_characters 200704L
// CXX14-NEXT: #define __cpp_unicode_literals 200710L
// CXX14-NEXT: #define __cpp_user_defined_literals 200809L
// CXX14-NEXT: #define __cpp_variable_templates 201304L
// CXX14-NEXT: #define __cpp_variadic_templates 200704L
// CXX14-NOT: #define{{.*}}

// CXX17-NOT: #define{{.*}}
// CXX17: #define _BUILTIN_LAUNDER_SUPPORTED 1
// CXX17-NEXT: #define _CONSTEXPR_CHAR_TRAITS_SUPPORTED 1
// CXX17-NEXT: #define _CPPRTTI 1
// CXX17-NEXT: #define _CRT_USE_BUILTIN_OFFSETOF 1
// CXX17-NEXT: #define _HAS_CHAR16_T_LANGUAGE_SUPPORT 1
// CXX17-NEXT: #define _INTEGRAL_MAX_BITS 64
// CXX17-NEXT: #define _IS_ASSIGNABLE_NOCHECK_SUPPORTED 1
// CXX17-NEXT: #define _MSC_BUILD {{[0-9]+}}
// CXX17-NEXT: #define _MSC_EXTENSIONS 1
// CXX17-NEXT: #define _MSC_FULL_VER {{[0-9]+}}
// CXX17-NEXT: #define _MSC_VER {{[0-9]+}}
// CXX17-NEXT: #define _MSVC_CONSTEXPR_ATTRIBUTE 1
// CXX17-NEXT: #define _MSVC_EXECUTION_CHARACTER_SET 1252
// CXX17-NEXT: #define _MSVC_LANG 201703L
// CXX17-NEXT: #define _MSVC_MT 1
// CXX17-NEXT: #define _MSVC_TRADITIONAL 0
// CXX17-NEXT: #define _MSVC_WARNING_LEVEL 1L
// CXX17-NEXT: #define _MT 1
// CXX17-NEXT: #define _M_AMD64 100
// CXX17-NEXT: #define _M_X64 100
// CXX17-NEXT: #define _NATIVE_NULLPTR_SUPPORTED 1
// CXX17-NEXT: #define _NATIVE_WCHAR_T_DEFINED 1
// CXX17-NEXT: #define _NOEXCEPT_TYPES_SUPPORTED 1
// CXX17-NEXT: #define _WCHAR_T_DEFINED 1
// CXX17-NEXT: #define _WIN32 1
// CXX17-NEXT: #define _WIN64 1
// CXX17-NEXT: #define __BOOL_DEFINED 1
// CXX17-NEXT: #define __OPENRT__ {{[0-9]+}}
// CXX17-NEXT: #define __STDCPP_DEFAULT_NEW_ALIGNMENT__ 16ull
// CXX17-NEXT: #define __STDCPP_THREADS__ 1
// CXX17-NEXT: #define __STDC_HOSTED__ 1
// CXX17-NEXT: #define __cplusplus 199711L
// CXX17-NEXT: #define __cpp_aggregate_bases 201603L
// CXX17-NEXT: #define __cpp_aggregate_nsdmi 201304L
// CXX17-NEXT: #define __cpp_alias_templates 200704L
// CXX17-NEXT: #define __cpp_aligned_new 201606L
// CXX17-NEXT: #define __cpp_attributes 200809L
// CXX17-NEXT: #define __cpp_binary_literals 201304L
// CXX17-NEXT: #define __cpp_capture_star_this 201603L
// CXX17-NEXT: #define __cpp_constexpr 201603L
// CXX17-NEXT: #define __cpp_decltype 200707L
// CXX17-NEXT: #define __cpp_decltype_auto 201304L
// CXX17-NEXT: #define __cpp_deduction_guides 201703L
// CXX17-NEXT: #define __cpp_delegating_constructors 200604L
// CXX17-NEXT: #define __cpp_enumerator_attributes 201411L
// CXX17-NEXT: #define __cpp_fold_expressions 201603L
// CXX17-NEXT: #define __cpp_generic_lambdas 201304L
// CXX17-NEXT: #define __cpp_guaranteed_copy_elision 201606L
// CXX17-NEXT: #define __cpp_hex_float 201603L
// CXX17-NEXT: #define __cpp_if_constexpr 201606L
// CXX17-NEXT: #define __cpp_inheriting_constructors 201511L
// CXX17-NEXT: #define __cpp_init_captures 201304L
// CXX17-NEXT: #define __cpp_initializer_lists 200806L
// CXX17-NEXT: #define __cpp_inline_variables 201606L
// CXX17-NEXT: #define __cpp_lambdas 200907L
// CXX17-NEXT: #define __cpp_namespace_attributes 201411L
// CXX17-NEXT: #define __cpp_noexcept_function_type 201510L
// CXX17-NEXT: #define __cpp_nontype_template_args 201411L
// CXX17-NEXT: #define __cpp_nontype_template_parameter_auto 201606L
// CXX17-NEXT: #define __cpp_nsdmi 200809L
// CXX17-NEXT: #define __cpp_range_based_for 202211L
// CXX17-NEXT: #define __cpp_raw_strings 200710L
// CXX17-NEXT: #define __cpp_ref_qualifiers 200710L
// CXX17-NEXT: #define __cpp_return_type_deduction 201304L
// CXX17-NEXT: #define __cpp_rtti 199711L
// CXX17-NEXT: #define __cpp_rvalue_references 200610L
// CXX17-NEXT: #define __cpp_sized_deallocation 201309L
// CXX17-NEXT: #define __cpp_static_assert 201411L
// CXX17-NEXT: #define __cpp_structured_bindings 201606L
// CXX17-NEXT: #define __cpp_template_template_args 201611L
// CXX17-NEXT: #define __cpp_threadsafe_static_init 200806L
// CXX17-NEXT: #define __cpp_unicode_characters 200704L
// CXX17-NEXT: #define __cpp_unicode_literals 200710L
// CXX17-NEXT: #define __cpp_user_defined_literals 200809L
// CXX17-NEXT: #define __cpp_variable_templates 201304L
// CXX17-NEXT: #define __cpp_variadic_templates 200704L
// CXX17-NEXT: #define __cpp_variadic_using 201611L
// CXX17-NOT: #define{{.*}}

// CXX20-NOT: #define{{.*}}
// CXX20: #define _BUILTIN_LAUNDER_SUPPORTED 1
// CXX20-NEXT: #define _CONSTEXPR_CHAR_TRAITS_SUPPORTED 1
// CXX20-NEXT: #define _CPPRTTI 1
// CXX20-NEXT: #define _CRT_USE_BUILTIN_OFFSETOF 1
// CXX20-NEXT: #define _HAS_CHAR16_T_LANGUAGE_SUPPORT 1
// CXX20-NEXT: #define _INTEGRAL_MAX_BITS 64
// CXX20-NEXT: #define _IS_ASSIGNABLE_NOCHECK_SUPPORTED 1
// CXX20-NEXT: #define _MSC_BUILD {{[0-9]+}}
// CXX20-NEXT: #define _MSC_EXTENSIONS 1
// CXX20-NEXT: #define _MSC_FULL_VER {{[0-9]+}}
// CXX20-NEXT: #define _MSC_VER {{[0-9]+}}
// CXX20-NEXT: #define _MSVC_CONSTEXPR_ATTRIBUTE 1
// CXX20-NEXT: #define _MSVC_EXECUTION_CHARACTER_SET 1252
// CXX20-NEXT: #define _MSVC_LANG 202002L
// CXX20-NEXT: #define _MSVC_MT 1
// CXX20-NEXT: #define _MSVC_TRADITIONAL 0
// CXX20-NEXT: #define _MSVC_WARNING_LEVEL 1L
// CXX20-NEXT: #define _MT 1
// CXX20-NEXT: #define _M_AMD64 100
// CXX20-NEXT: #define _M_X64 100
// CXX20-NEXT: #define _NATIVE_NULLPTR_SUPPORTED 1
// CXX20-NEXT: #define _NATIVE_WCHAR_T_DEFINED 1
// CXX20-NEXT: #define _NOEXCEPT_TYPES_SUPPORTED 1
// CXX20-NEXT: #define _WCHAR_T_DEFINED 1
// CXX20-NEXT: #define _WIN32 1
// CXX20-NEXT: #define _WIN64 1
// CXX20-NEXT: #define __BOOL_DEFINED 1
// CXX20-NEXT: #define __OPENRT__ {{[0-9]+}}
// CXX20-NEXT: #define __STDCPP_DEFAULT_NEW_ALIGNMENT__ 16ull
// CXX20-NEXT: #define __STDCPP_THREADS__ 1
// CXX20-NEXT: #define __STDC_HOSTED__ 1
// CXX20-NEXT: #define __cplusplus 199711L
// CXX20-NEXT: #define __cpp_aggregate_bases 201603L
// CXX20-NEXT: #define __cpp_aggregate_nsdmi 201304L
// CXX20-NEXT: #define __cpp_aggregate_paren_init 201902L
// CXX20-NEXT: #define __cpp_alias_templates 200704L
// CXX20-NEXT: #define __cpp_aligned_new 201606L
// CXX20-NEXT: #define __cpp_attributes 200809L
// CXX20-NEXT: #define __cpp_binary_literals 201304L
// CXX20-NEXT: #define __cpp_capture_star_this 201603L
// CXX20-NEXT: #define __cpp_char8_t 202207L
// CXX20-NEXT: #define __cpp_concepts 202002L
// CXX20-NEXT: #define __cpp_conditional_explicit 201806L
// CXX20-NEXT: #define __cpp_consteval 201811L
// CXX20-NEXT: #define __cpp_constexpr 202002L
// CXX20-NEXT: #define __cpp_constexpr_dynamic_alloc 201907L
// CXX20-NEXT: #define __cpp_constinit 201907L
// CXX20-NEXT: #define __cpp_decltype 200707L
// CXX20-NEXT: #define __cpp_decltype_auto 201304L
// CXX20-NEXT: #define __cpp_deduction_guides 201907L
// CXX20-NEXT: #define __cpp_delegating_constructors 200604L
// CXX20-NEXT: #define __cpp_designated_initializers 201707L
// CXX20-NEXT: #define __cpp_enumerator_attributes 201411L
// CXX20-NEXT: #define __cpp_fold_expressions 201603L
// CXX20-NEXT: #define __cpp_generic_lambdas 201707L
// CXX20-NEXT: #define __cpp_guaranteed_copy_elision 201606L
// CXX20-NEXT: #define __cpp_hex_float 201603L
// CXX20-NEXT: #define __cpp_if_constexpr 201606L
// CXX20-NEXT: #define __cpp_impl_coroutine 201902L
// CXX20-NEXT: #define __cpp_impl_destroying_delete 201806L
// CXX20-NEXT: #define __cpp_impl_three_way_comparison 201907L
// CXX20-NEXT: #define __cpp_inheriting_constructors 201511L
// CXX20-NEXT: #define __cpp_init_captures 201803L
// CXX20-NEXT: #define __cpp_initializer_lists 200806L
// CXX20-NEXT: #define __cpp_inline_variables 201606L
// CXX20-NEXT: #define __cpp_lambdas 200907L
// CXX20-NEXT: #define __cpp_modules 201907L
// CXX20-NEXT: #define __cpp_namespace_attributes 201411L
// CXX20-NEXT: #define __cpp_noexcept_function_type 201510L
// CXX20-NEXT: #define __cpp_nontype_template_args 201911L
// CXX20-NEXT: #define __cpp_nontype_template_parameter_auto 201606L
// CXX20-NEXT: #define __cpp_nsdmi 200809L
// CXX20-NEXT: #define __cpp_range_based_for 202211L
// CXX20-NEXT: #define __cpp_raw_strings 200710L
// CXX20-NEXT: #define __cpp_ref_qualifiers 200710L
// CXX20-NEXT: #define __cpp_return_type_deduction 201304L
// CXX20-NEXT: #define __cpp_rtti 199711L
// CXX20-NEXT: #define __cpp_rvalue_references 200610L
// CXX20-NEXT: #define __cpp_sized_deallocation 201309L
// CXX20-NEXT: #define __cpp_static_assert 201411L
// CXX20-NEXT: #define __cpp_structured_bindings 201606L
// CXX20-NEXT: #define __cpp_template_template_args 201611L
// CXX20-NEXT: #define __cpp_threadsafe_static_init 200806L
// CXX20-NEXT: #define __cpp_unicode_characters 200704L
// CXX20-NEXT: #define __cpp_unicode_literals 200710L
// CXX20-NEXT: #define __cpp_user_defined_literals 200809L
// CXX20-NEXT: #define __cpp_using_enum 201907L
// CXX20-NEXT: #define __cpp_variable_templates 201304L
// CXX20-NEXT: #define __cpp_variadic_templates 200704L
// CXX20-NEXT: #define __cpp_variadic_using 201611L
// CXX20-NOT: #define{{.*}}

// LATEST-NOT: #define{{.*}}
// LATEST: #define _BUILTIN_LAUNDER_SUPPORTED 1
// LATEST-NEXT: #define _CONSTEXPR_CHAR_TRAITS_SUPPORTED 1
// LATEST-NEXT: #define _CPPRTTI 1
// LATEST-NEXT: #define _CRT_USE_BUILTIN_OFFSETOF 1
// LATEST-NEXT: #define _HAS_CHAR16_T_LANGUAGE_SUPPORT 1
// LATEST-NEXT: #define _INTEGRAL_MAX_BITS 64
// LATEST-NEXT: #define _IS_ASSIGNABLE_NOCHECK_SUPPORTED 1
// LATEST-NEXT: #define _MSC_BUILD {{[0-9]+}}
// LATEST-NEXT: #define _MSC_EXTENSIONS 1
// LATEST-NEXT: #define _MSC_FULL_VER {{[0-9]+}}
// LATEST-NEXT: #define _MSC_VER {{[0-9]+}}
// LATEST-NEXT: #define _MSVC_CONSTEXPR_ATTRIBUTE 1
// LATEST-NEXT: #define _MSVC_EXECUTION_CHARACTER_SET 1252
// LATEST-NEXT: #define _MSVC_LANG 202400L
// LATEST-NEXT: #define _MSVC_MT 1
// LATEST-NEXT: #define _MSVC_TRADITIONAL 0
// LATEST-NEXT: #define _MSVC_WARNING_LEVEL 1L
// LATEST-NEXT: #define _MT 1
// LATEST-NEXT: #define _M_AMD64 100
// LATEST-NEXT: #define _M_X64 100
// LATEST-NEXT: #define _NATIVE_NULLPTR_SUPPORTED 1
// LATEST-NEXT: #define _NATIVE_WCHAR_T_DEFINED 1
// LATEST-NEXT: #define _NOEXCEPT_TYPES_SUPPORTED 1
// LATEST-NEXT: #define _WCHAR_T_DEFINED 1
// LATEST-NEXT: #define _WIN32 1
// LATEST-NEXT: #define _WIN64 1
// LATEST-NEXT: #define __BOOL_DEFINED 1
// LATEST-NEXT: #define __OPENRT__ {{[0-9]+}}
// LATEST-NEXT: #define __STDCPP_DEFAULT_NEW_ALIGNMENT__ 16ull
// LATEST-NEXT: #define __STDCPP_THREADS__ 1
// LATEST-NEXT: #define __STDC_HOSTED__ 1
// LATEST-NEXT: #define __cplusplus 199711L
// LATEST-NEXT: #define __cpp_aggregate_bases 201603L
// LATEST-NEXT: #define __cpp_aggregate_nsdmi 201304L
// LATEST-NEXT: #define __cpp_aggregate_paren_init 201902L
// LATEST-NEXT: #define __cpp_alias_templates 200704L
// LATEST-NEXT: #define __cpp_aligned_new 201606L
// LATEST-NEXT: #define __cpp_attributes 200809L
// LATEST-NEXT: #define __cpp_binary_literals 201304L
// LATEST-NEXT: #define __cpp_capture_star_this 201603L
// LATEST-NEXT: #define __cpp_char8_t 202207L
// LATEST-NEXT: #define __cpp_concepts 202002L
// LATEST-NEXT: #define __cpp_conditional_explicit 201806L
// LATEST-NEXT: #define __cpp_consteval 201811L
// LATEST-NEXT: #define __cpp_constexpr 202002L
// LATEST-NEXT: #define __cpp_constexpr_dynamic_alloc 201907L
// LATEST-NEXT: #define __cpp_constinit 201907L
// LATEST-NEXT: #define __cpp_decltype 200707L
// LATEST-NEXT: #define __cpp_decltype_auto 201304L
// LATEST-NEXT: #define __cpp_deduction_guides 201907L
// LATEST-NEXT: #define __cpp_delegating_constructors 200604L
// LATEST-NEXT: #define __cpp_designated_initializers 201707L
// LATEST-NEXT: #define __cpp_enumerator_attributes 201411L
// LATEST-NEXT: #define __cpp_explicit_this_parameter 202110L
// LATEST-NEXT: #define __cpp_fold_expressions 201603L
// LATEST-NEXT: #define __cpp_generic_lambdas 201707L
// LATEST-NEXT: #define __cpp_guaranteed_copy_elision 201606L
// LATEST-NEXT: #define __cpp_hex_float 201603L
// LATEST-NEXT: #define __cpp_if_consteval 202106L
// LATEST-NEXT: #define __cpp_if_constexpr 201606L
// LATEST-NEXT: #define __cpp_impl_coroutine 201902L
// LATEST-NEXT: #define __cpp_impl_destroying_delete 201806L
// LATEST-NEXT: #define __cpp_impl_three_way_comparison 201907L
// LATEST-NEXT: #define __cpp_implicit_move 202207L
// LATEST-NEXT: #define __cpp_inheriting_constructors 201511L
// LATEST-NEXT: #define __cpp_init_captures 201803L
// LATEST-NEXT: #define __cpp_initializer_lists 200806L
// LATEST-NEXT: #define __cpp_inline_variables 201606L
// LATEST-NEXT: #define __cpp_lambdas 200907L
// LATEST-NEXT: #define __cpp_modules 201907L
// LATEST-NEXT: #define __cpp_multidimensional_subscript 202211L
// LATEST-NEXT: #define __cpp_namespace_attributes 201411L
// LATEST-NEXT: #define __cpp_noexcept_function_type 201510L
// LATEST-NEXT: #define __cpp_nontype_template_args 201911L
// LATEST-NEXT: #define __cpp_nontype_template_parameter_auto 201606L
// LATEST-NEXT: #define __cpp_nsdmi 200809L
// LATEST-NEXT: #define __cpp_range_based_for 202211L
// LATEST-NEXT: #define __cpp_raw_strings 200710L
// LATEST-NEXT: #define __cpp_ref_qualifiers 200710L
// LATEST-NEXT: #define __cpp_return_type_deduction 201304L
// LATEST-NEXT: #define __cpp_rtti 199711L
// LATEST-NEXT: #define __cpp_rvalue_references 200610L
// LATEST-NEXT: #define __cpp_size_t_suffix 202011L
// LATEST-NEXT: #define __cpp_sized_deallocation 201309L
// LATEST-NEXT: #define __cpp_static_assert 201411L
// LATEST-NEXT: #define __cpp_static_call_operator 202207L
// LATEST-NEXT: #define __cpp_structured_bindings 201606L
// LATEST-NEXT: #define __cpp_template_template_args 201611L
// LATEST-NEXT: #define __cpp_threadsafe_static_init 200806L
// LATEST-NEXT: #define __cpp_unicode_characters 200704L
// LATEST-NEXT: #define __cpp_unicode_literals 200710L
// LATEST-NEXT: #define __cpp_user_defined_literals 200809L
// LATEST-NEXT: #define __cpp_using_enum 201907L
// LATEST-NEXT: #define __cpp_variable_templates 201304L
// LATEST-NEXT: #define __cpp_variadic_templates 200704L
// LATEST-NEXT: #define __cpp_variadic_using 201611L
// LATEST-NOT: #define{{.*}}

// C-NOT: #define{{.*}}
// C: #define _INTEGRAL_MAX_BITS 64
// C-NEXT: #define _IS_ASSIGNABLE_NOCHECK_SUPPORTED 1
// C-NEXT: #define _MSC_BUILD {{[0-9]+}}
// C-NEXT: #define _MSC_EXTENSIONS 1
// C-NEXT: #define _MSC_FULL_VER {{[0-9]+}}
// C-NEXT: #define _MSC_VER {{[0-9]+}}
// C-NEXT: #define _MSVC_EXECUTION_CHARACTER_SET 1252
// C-NEXT: #define _MSVC_MT 1
// C-NEXT: #define _MSVC_TRADITIONAL 0
// C-NEXT: #define _MSVC_WARNING_LEVEL 1L
// C-NEXT: #define _MT 1
// C-NEXT: #define _M_AMD64 100
// C-NEXT: #define _M_X64 100
// C-NEXT: #define _WIN32 1
// C-NEXT: #define _WIN64 1
// C-NEXT: #define __OPENRT__ {{[0-9]+}}
// C-NEXT: #define __STDC_HOSTED__ 1
// C-NOT: #define{{.*}}

// C17-NOT: #define{{.*}}
// C17: #define _INTEGRAL_MAX_BITS 64
// C17-NEXT: #define _IS_ASSIGNABLE_NOCHECK_SUPPORTED 1
// C17-NEXT: #define _MSC_BUILD {{[0-9]+}}
// C17-NEXT: #define _MSC_EXTENSIONS 1
// C17-NEXT: #define _MSC_FULL_VER {{[0-9]+}}
// C17-NEXT: #define _MSC_VER {{[0-9]+}}
// C17-NEXT: #define _MSVC_EXECUTION_CHARACTER_SET 1252
// C17-NEXT: #define _MSVC_MT 1
// C17-NEXT: #define _MSVC_TRADITIONAL 0
// C17-NEXT: #define _MSVC_WARNING_LEVEL 1L
// C17-NEXT: #define _MT 1
// C17-NEXT: #define _M_AMD64 100
// C17-NEXT: #define _M_X64 100
// C17-NEXT: #define _WIN32 1
// C17-NEXT: #define _WIN64 1
// C17-NEXT: #define __OPENRT__ {{[0-9]+}}
// C17-NEXT: #define __STDC_HOSTED__ 1
// C17-NEXT: #define __STDC_NO_ATOMICS__ 1
// C17-NEXT: #define __STDC_NO_COMPLEX__ 1
// C17-NEXT: #define __STDC_NO_VLA__ 1
// C17-NEXT: #define __STDC_VERSION__ 201710L
// C17-NOT: #define{{.*}}

// X86-NOT: #define{{.*}}
// X86: #define _BUILTIN_LAUNDER_SUPPORTED 1
// X86-NEXT: #define _CONSTEXPR_CHAR_TRAITS_SUPPORTED 1
// X86-NEXT: #define _CPPRTTI 1
// X86-NEXT: #define _CRT_USE_BUILTIN_OFFSETOF 1
// X86-NEXT: #define _HAS_CHAR16_T_LANGUAGE_SUPPORT 1
// X86-NEXT: #define _INTEGRAL_MAX_BITS 64
// X86-NEXT: #define _IS_ASSIGNABLE_NOCHECK_SUPPORTED 1
// X86-NEXT: #define _MSC_BUILD {{[0-9]+}}
// X86-NEXT: #define _MSC_EXTENSIONS 1
// X86-NEXT: #define _MSC_FULL_VER {{[0-9]+}}
// X86-NEXT: #define _MSC_VER {{[0-9]+}}
// X86-NEXT: #define _MSVC_CONSTEXPR_ATTRIBUTE 1
// X86-NEXT: #define _MSVC_EXECUTION_CHARACTER_SET 1252
// X86-NEXT: #define _MSVC_LANG 201703L
// X86-NEXT: #define _MSVC_MT 1
// X86-NEXT: #define _MSVC_TRADITIONAL 0
// X86-NEXT: #define _MSVC_WARNING_LEVEL 1L
// X86-NEXT: #define _MT 1
// X86-NEXT: #define _M_IX86 600
// X86-NEXT: #define _M_IX86_FP 2
// X86-NEXT: #define _NATIVE_NULLPTR_SUPPORTED 1
// X86-NEXT: #define _NATIVE_WCHAR_T_DEFINED 1
// X86-NEXT: #define _NOEXCEPT_TYPES_SUPPORTED 1
// X86-NEXT: #define _WCHAR_T_DEFINED 1
// X86-NEXT: #define _WIN32 1
// X86-NEXT: #define __BOOL_DEFINED 1
// X86-NEXT: #define __OPENRT__ {{[0-9]+}}
// X86-NEXT: #define __STDCPP_DEFAULT_NEW_ALIGNMENT__ 8u
// X86-NEXT: #define __STDCPP_THREADS__ 1
// X86-NEXT: #define __STDC_HOSTED__ 1
// X86-NEXT: #define __cplusplus 199711L
// X86-NEXT: #define __cpp_aggregate_bases 201603L
// X86-NEXT: #define __cpp_aggregate_nsdmi 201304L
// X86-NEXT: #define __cpp_alias_templates 200704L
// X86-NEXT: #define __cpp_aligned_new 201606L
// X86-NEXT: #define __cpp_attributes 200809L
// X86-NEXT: #define __cpp_binary_literals 201304L
// X86-NEXT: #define __cpp_capture_star_this 201603L
// X86-NEXT: #define __cpp_constexpr 201603L
// X86-NEXT: #define __cpp_decltype 200707L
// X86-NEXT: #define __cpp_decltype_auto 201304L
// X86-NEXT: #define __cpp_deduction_guides 201703L
// X86-NEXT: #define __cpp_delegating_constructors 200604L
// X86-NEXT: #define __cpp_enumerator_attributes 201411L
// X86-NEXT: #define __cpp_fold_expressions 201603L
// X86-NEXT: #define __cpp_generic_lambdas 201304L
// X86-NEXT: #define __cpp_guaranteed_copy_elision 201606L
// X86-NEXT: #define __cpp_hex_float 201603L
// X86-NEXT: #define __cpp_if_constexpr 201606L
// X86-NEXT: #define __cpp_inheriting_constructors 201511L
// X86-NEXT: #define __cpp_init_captures 201304L
// X86-NEXT: #define __cpp_initializer_lists 200806L
// X86-NEXT: #define __cpp_inline_variables 201606L
// X86-NEXT: #define __cpp_lambdas 200907L
// X86-NEXT: #define __cpp_namespace_attributes 201411L
// X86-NEXT: #define __cpp_noexcept_function_type 201510L
// X86-NEXT: #define __cpp_nontype_template_args 201411L
// X86-NEXT: #define __cpp_nontype_template_parameter_auto 201606L
// X86-NEXT: #define __cpp_nsdmi 200809L
// X86-NEXT: #define __cpp_range_based_for 202211L
// X86-NEXT: #define __cpp_raw_strings 200710L
// X86-NEXT: #define __cpp_ref_qualifiers 200710L
// X86-NEXT: #define __cpp_return_type_deduction 201304L
// X86-NEXT: #define __cpp_rtti 199711L
// X86-NEXT: #define __cpp_rvalue_references 200610L
// X86-NEXT: #define __cpp_sized_deallocation 201309L
// X86-NEXT: #define __cpp_static_assert 201411L
// X86-NEXT: #define __cpp_structured_bindings 201606L
// X86-NEXT: #define __cpp_template_template_args 201611L
// X86-NEXT: #define __cpp_threadsafe_static_init 200806L
// X86-NEXT: #define __cpp_unicode_characters 200704L
// X86-NEXT: #define __cpp_unicode_literals 200710L
// X86-NEXT: #define __cpp_user_defined_literals 200809L
// X86-NEXT: #define __cpp_variable_templates 201304L
// X86-NEXT: #define __cpp_variadic_templates 200704L
// X86-NEXT: #define __cpp_variadic_using 201611L
// X86-NOT: #define{{.*}}
