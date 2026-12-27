/* stdbool.h --- 真偽の型 (C99 7.16。第 29 世代)
 *
 * 我々の cc に _Bool は無いので int で代える。Linux の modpost が使う。
 */
#ifndef _STDBOOL_H
#define _STDBOOL_H

#define bool int
#define true 1
#define false 0
#define __bool_true_false_are_defined 1

#endif
