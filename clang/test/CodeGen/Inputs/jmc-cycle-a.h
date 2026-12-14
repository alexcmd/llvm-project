// JMC include-cycle input: a.h -> b.h -> a.h (ordinary guards, as in the STL).
#ifndef JMC_CYCLE_A_H
#define JMC_CYCLE_A_H
#include "jmc-cycle-b.h"
int jmc_cycle_a(void);
#endif
