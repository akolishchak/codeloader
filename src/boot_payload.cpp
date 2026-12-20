//
// CodeLoader, boot_payload.dylib
//
// The library exports:
// - boot_loader() - is mach thread function called via thread_create_running
// - boot_loader_pthread() - is pthread function launched from boot_loader()
// 
// Created by Andrey Kolishchak
//

#include "context.h"

//
// Mach thread function called via thread_create_running()
//
extern "C" void boot_loader(LoaderContext* context) {
    const FunctionTable& functions = context->functions;
    auto boot_loader_pthread = context->boot_loader_pthread;
    //
    // Create a new pthread in the target process to load the target payload dylib
    //
    PthreadContext pthread_context;
    pthread_context.functions = &functions;
    pthread_context.dylib_path = context->dylib_path;
    pthread_context.function_name = context->function_name;
    pthread_context.result = &context->result;
    //
    // mach port for waiting loop
    // 
    task_t task = *functions.mach_task_self_;
    kern_return_t kr = functions.mach_port_allocate(task, MACH_PORT_RIGHT_RECEIVE, &pthread_context.port);
    if (kr != KERN_SUCCESS) {
        *pthread_context.result = -1;
        return;
    }
    //
    // the current thread to be terminated from the pthread after the dylib is loaded and the function is called
    //
    pthread_context.thread = functions.mach_thread_self();
    //
    // Spwan a pthread in the target process to loads and starts payload
    //
    pthread_t thread;
    kr = functions.pthread_create_from_mach_thread(&thread, nullptr, boot_loader_pthread, &pthread_context);
    if (kr != KERN_SUCCESS) {
        functions.mach_port_mod_refs(task, pthread_context.port, MACH_PORT_RIGHT_RECEIVE, -1);
        *pthread_context.result = -2;
        return;
    }
    //
    // infinite wait loop, waiting for thread to be terminated from the outside
    //
    while (true) {
        mach_msg_header_t msg;
        functions.mach_msg(
            &msg,
            MACH_RCV_MSG,
            0,
            sizeof(msg),
            pthread_context.port,
            MACH_MSG_TIMEOUT_NONE,
            MACH_PORT_NULL
        );
    }
}

//
// Pthread function launched from boot_loader()
//
extern "C" void* boot_loader_pthread(void* context) {
    auto* pthread_context = static_cast<PthreadContext*>(context);
    const FunctionTable* functions = pthread_context->functions;
    //
    // Load the payload dylib and call the target function
    //
    void* handle = functions->dlopen(pthread_context->dylib_path, RTLD_NOW | RTLD_GLOBAL);
    if (handle) {
        void* symbol = functions->dlsym(handle, pthread_context->function_name);
        if (symbol) {
            using FunctionType = int (*)();
            FunctionType function = reinterpret_cast<FunctionType>(symbol);
            *pthread_context->result = function();
        } else {
            *pthread_context->result = -3;
        }
    } else {
        *pthread_context->result = -4;
    }
    //
    // Clean up and terminate the mach thread
    //
    functions->pthread_detach(functions->pthread_self());
    auto port = pthread_context->port;
    auto task = *functions->mach_task_self_;
    auto mach_thread_self_ptr = functions->mach_port_mod_refs;
    functions->thread_terminate(pthread_context->thread);
    mach_thread_self_ptr(task, port, MACH_PORT_RIGHT_RECEIVE, -1);

    return nullptr;
}
