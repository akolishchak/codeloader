//
// CodeLoader
// 
// Created by Andrey Kolishchak
//

#pragma once

#include <cstdint>
#include <dlfcn.h>
#include <mach/mach.h>
#include <pthread.h>
#include <pthread/pthread_spis.h>
#include <type_traits>

//
// Function table for the functions to be used by boot_payload
//
struct FunctionTable {
    decltype(&::dlopen) dlopen;
    decltype(&::dlsym) dlsym;

    decltype(&::mach_msg) mach_msg;
    decltype(&::mach_port_allocate) mach_port_allocate;
    decltype(&::mach_port_mod_refs) mach_port_mod_refs;

    decltype(&::mach_task_self_) mach_task_self_;
    decltype(&::mach_thread_self) mach_thread_self;

    decltype(&::pthread_create_from_mach_thread) pthread_create_from_mach_thread;
    decltype(&::pthread_detach) pthread_detach;
    decltype(&::pthread_self) pthread_self;

    decltype(&::thread_terminate) thread_terminate;
};

static_assert(sizeof(FunctionTable) == 11 * sizeof(void*));
static_assert(std::is_standard_layout_v<FunctionTable>);
static_assert(std::is_trivially_copyable_v<FunctionTable>);

//
// pthread context
//
struct PthreadContext {
    const FunctionTable* functions;
    const char* dylib_path;
    const char* function_name;
    int32_t* result;
    thread_port_t thread;
    mach_port_t port;
};

using BootLoaderPthread = void* (*)(void*);

//
// mach thread context
//
struct LoaderContext {
    FunctionTable functions;
    BootLoaderPthread boot_loader_pthread;
    char dylib_path[256];
    char function_name[64];
    int32_t result;
    alignas(16) uint8_t stack_storage[0x4000];
};

//
// boot_loader.ydlib exports
//
extern "C" void boot_loader(LoaderContext* context);
extern "C" void* boot_loader_pthread(void* context);
