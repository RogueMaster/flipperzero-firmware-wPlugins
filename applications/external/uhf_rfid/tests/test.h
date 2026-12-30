#pragma once
#include <stdio.h>

extern int checks, failures;
extern const char* test_name;

#define CHECK(condition)                                                         \
    do {                                                                         \
        checks++;                                                                \
        if(!(condition)) {                                                       \
            failures++;                                                          \
            printf("FAILED %s, line %d: %s\n", test_name, __LINE__, #condition); \
        }                                                                        \
    } while(0)

// test_files.c
void test_file_save_and_load(void);
void test_file_update(void);
void test_file_save_list(void);
void test_file_unread_user(void);
void test_file_save_again(void);
void test_file_save_one_then_all(void);
void test_file_many_saves(void);
void test_file_settings(void);
