
#define ASSERT_FAIL()                  //do { ut_on_assert_fail(false); } while(0)
#define ASSERT_TRUE(x)                 //do { ut_assert_true(x); } while(0)
#define ASSERT_FALSE(x)                //do { ut_assert_false(x); } while(0)
#define ASSERT_EQUAL(expected, actual) //do { ut_assert_equal(expected, actual); } while(0)
#define ASSERT_NOT_NULL(ptr)           //do { ut_assert_not_null(ptr); } while(0)
#define ASSERT_NULL(ptr)               //do { ut_assert_null(ptr); } while(0)


/* Weak default implementations */
// WEAK void ut_on_assert_fail(bool condition) { (void)condition; }
// WEAK void ut_assert_true(bool condition)    { (void)condition; }
// WEAK void ut_assert_false(bool condition)   { (void)condition; }
// WEAK void ut_assert_equal(int expected, int actual) { (void)expected; (void)actual; }
// WEAK void ut_assert_not_null(const void *ptr) { (void)ptr; }
// WEAK void ut_assert_null(const void *ptr)     { (void)ptr; }

// typedef enum {
//     UT_ASSERT_FAIL = 0,
//     UT_ASSERT_TRUE,
//     UT_ASSERT_FALSE,
//     UT_ASSERT_EQUAL,
//     UT_ASSERT_NOT_NULL,
//     UT_ASSERT_NULL,
//     UT_ASSERT_COUNT
// } ut_assert_id_t;