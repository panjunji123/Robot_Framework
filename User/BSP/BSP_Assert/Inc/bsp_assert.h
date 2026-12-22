/* bsp_assert.h */
#ifndef BSP_ASSERT_ENABLE
#define BSP_ASSERT_ENABLE 1
#endif

/* 第 4 个参数 msg 允许为空串，不允许 NULL */
void BSP_Assert_Failed(const char* file, int line,
                       const char* expr, const char* msg);

#if BSP_ASSERT_ENABLE
/* 用法 1：BSP_ASSERT(x)
 * 用法 2：BSP_ASSERT(x, "gpio is null")   <-- 消息必须是字符串字面量
 *        （多个字面量可以写成 "a" "b"，预处理会拼接） */
#define BSP_ASSERT(expr, ...)                                            \
    do {                                                                 \
        if (!(expr))                                                     \
            BSP_Assert_Failed(__FILE__, __LINE__, #expr, "" __VA_ARGS__);\
    } while (0)
#else
/* 关闭时仍做类型检查，但不求值、不求值消息 */
#define BSP_ASSERT(expr, ...)                                            \
    do { (void)sizeof(expr); (void)sizeof("" __VA_ARGS__); } while (0)
#endif