#pragma once
#define TEST_UCRT_TGMATH 1
#define sqrt(x) _Generic((x), float: 1, default: 2)
