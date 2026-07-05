#include <unity.h>
#include <Arduino.h>
#include "mystrlib.h"

void setUp(void) {}
void tearDown(void) {}

static void test_sprintInt_positive_single_digit(void) {
    char buf[16];
    byte len = sprintInt(buf, 7);
    buf[len] = '\0';
    TEST_ASSERT_EQUAL_STRING("7", buf);
}

static void test_sprintInt_positive_multi_digit(void) {
    char buf[16];
    byte len = sprintInt(buf, 1234);
    buf[len] = '\0';
    TEST_ASSERT_EQUAL_STRING("1234", buf);
}

static void test_sprintInt_zero(void) {
    char buf[16];
    byte len = sprintInt(buf, 0);
    buf[len] = '\0';
    TEST_ASSERT_EQUAL_STRING("0", buf);
}

static void test_sprintInt_negative(void) {
    char buf[16];
    byte len = sprintInt(buf, -42);
    buf[len] = '\0';
    TEST_ASSERT_EQUAL_STRING("-42", buf);
}

static void test_sprintInt_negative_single_digit(void) {
    char buf[16];
    byte len = sprintInt(buf, -5);
    buf[len] = '\0';
    TEST_ASSERT_EQUAL_STRING("-5", buf);
}

static void test_sprintFloat_whole_number(void) {
    char buf[16];
    byte len = sprintFloat(buf, 42.0f, 2);
    buf[len] = '\0';
    TEST_ASSERT_EQUAL_STRING("42.00", buf);
}

static void test_sprintFloat_fraction(void) {
    char buf[16];
    byte len = sprintFloat(buf, 3.14f, 2);
    buf[len] = '\0';
    TEST_ASSERT_EQUAL_STRING("3.14", buf);
}

static void test_sprintFloat_negative(void) {
    char buf[16];
    byte len = sprintFloat(buf, -1.5f, 1);
    buf[len] = '\0';
    TEST_ASSERT_EQUAL_STRING("-1.5", buf);
}

static void test_sprintFloat_zero_precision_rounds(void) {
    char buf[16];
    // precision==0 still adds the 0.5 rounding offset, so this rounds up to 100
    byte len = sprintFloat(buf, 99.7f, 0);
    buf[len] = '\0';
    TEST_ASSERT_EQUAL_STRING("100", buf);
}

static void test_sprintFloat_less_than_one(void) {
    char buf[16];
    byte len = sprintFloat(buf, 0.25f, 2);
    buf[len] = '\0';
    TEST_ASSERT_EQUAL_STRING("0.25", buf);
}

static void test_sprintFloat_rounds_up(void) {
    char buf[16];
    // 1.996 rounded to 2 decimals should carry into the integer part
    byte len = sprintFloat(buf, 1.996f, 2);
    buf[len] = '\0';
    TEST_ASSERT_EQUAL_STRING("2.00", buf);
}

int main(int argc, char **argv) {
    UNITY_BEGIN();
    RUN_TEST(test_sprintInt_positive_single_digit);
    RUN_TEST(test_sprintInt_positive_multi_digit);
    RUN_TEST(test_sprintInt_zero);
    RUN_TEST(test_sprintInt_negative);
    RUN_TEST(test_sprintInt_negative_single_digit);
    RUN_TEST(test_sprintFloat_whole_number);
    RUN_TEST(test_sprintFloat_fraction);
    RUN_TEST(test_sprintFloat_negative);
    RUN_TEST(test_sprintFloat_zero_precision_rounds);
    RUN_TEST(test_sprintFloat_less_than_one);
    RUN_TEST(test_sprintFloat_rounds_up);
    return UNITY_END();
}
