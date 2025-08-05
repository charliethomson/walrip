#ifndef __DA_H__
#define __DA_H__

/* zank u mizta zozing :3
 * https://github.com/tsoding/nob.h/blob/main/nob.h#L280 */

#ifndef _DA_ASSERT
#include <assert.h>
#define _DA_ASSERT assert
#endif // _DA_ASSERT

#ifndef _DA_REALLOC
#include <stdlib.h>
#define _DA_REALLOC realloc
#endif // _DA_REALLOC

#ifndef _DA_FREE
#include <stdlib.h>
#define _DA_FREE free
#endif // _DA_FREE

#ifndef _DA_MEMCPY
#include <string.h>
#define _DA_MEMCPY memcpy
#endif // _DA_MEMCPY

#define DA_T(N, I)                                                             \
  typedef struct {                                                             \
    I *items;                                                                  \
    size_t capacity, count;                                                    \
  } N;

#ifndef _DA_INITIAL_ALLOC
#define _DA_INITIAL_ALLOC 256
#endif // _DA_INITIAL_ALLOC

#define da_reserve(A, C)                                                       \
  do {                                                                         \
    if ((C) > (A)->capacity) {                                                 \
      if ((A)->capacity == 0) {                                                \
        (A)->capacity = _DA_INITIAL_ALLOC;                                     \
      }                                                                        \
      while ((C) > (A)->capacity) {                                            \
        (A)->capacity *= 2;                                                    \
      }                                                                        \
      (A)->items =                                                             \
          _DA_REALLOC((A)->items, (A)->capacity * sizeof(*(A)->items));        \
      _DA_ASSERT((A)->items != NULL && "Buy more RAM lol");                    \
    }                                                                          \
  } while (0)

#define da_append(A, I)                                                        \
  do {                                                                         \
    da_reserve((A), (A)->count + 1);                                           \
    (A)->items[(A)->count++] = (I);                                            \
  } while (0)

#define da_free(A) _DA_FREE((A).items)

#define da_append_many(A, I, C)                                                \
  do {                                                                         \
    da_reserve((A), (A)->count + (C));                                         \
    memcpy((A)->items + (A)->count, (I), (C) * sizeof(*(A)->items));           \
    (A)->count += (C);                                                         \
  } while (0)

#define da_resize(A, S)                                                        \
  do {                                                                         \
    da_reserve((A), S);                                                        \
    (A)->count = (S);                                                          \
  } while (0)

#define da_last(A) (A)->items[(_DA_ASSERT((A)->count > 0), (A)->count - 1)]
#define da_remove_unordered(A, I)                                              \
  do {                                                                         \
    size_t j = (I);                                                            \
    _DA_ASSERT(j < (A)->count);                                                \
    (A)->items[j] = (A)->items[--(A)->count];                                  \
  } while (0)

#define da_foreach(T, I, A)                                                    \
  for (T *I = (A)->items; I < (A)->items + (A)->count; ++I)

/**
 * | 05 | 10 | 15 | 20 | 25
 * shl-2
 * | 15 | 20 | 25 | 00 | 00
 */

#define da_lshift(A, C)                                                        \
  do {                                                                         \
    _DA_ASSERT(((C) < (A)->count) && "Dont shift off more than exists pls");   \
    _DA_MEMCPY((A)->items, (A)->items + (C),                                   \
               (sizeof((A)->items[0]) * ((A)->count - (C))));                  \
    (A)->count -= (C);                                                         \
  } while (0)

#endif // __DA_H__
