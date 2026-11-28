/*
 * pinyin_data.h — 拼音前缀与候选字表（数据来自 Chaos pinyin_data.rs）
 *
 * 生成物：`toolchain/packaging/gen_pinyin_data.py` 由 chaos 的 pinyin_data.rs 转出
 * `pinyin_data.c`。表结构：前缀 blob + 偏移表，候选 blob + 偏移表，COMPLETE 位标记
 * 「该前缀本身是完整音节」。
 */
#ifndef TIMETABLE_PINYIN_DATA_H
#define TIMETABLE_PINYIN_DATA_H

#include <stdint.h>

extern const uint32_t TT_PINYIN_COUNT;
extern const char TT_PINYIN_COMMON[];
extern const char TT_PINYIN_PREFIXES[];
extern const uint32_t TT_PINYIN_PREFIX_BYTES;
extern const char TT_PINYIN_CANDIDATES[];
extern const uint32_t TT_PINYIN_CANDIDATE_BYTES;
extern const uint32_t TT_PINYIN_PREFIX_OFF[];
extern const uint32_t TT_PINYIN_CANDIDATE_OFF[];
extern const uint8_t TT_PINYIN_COMPLETE[];

#endif /* TIMETABLE_PINYIN_DATA_H */
