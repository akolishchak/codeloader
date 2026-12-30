//
// CodeLoader, codeloader
// 
// Created by Andrey Kolishchak
//

#include <cstdint>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <sys/types.h>
#include <utility>
#include <dlfcn.h>
#include <libproc.h>
#include <mach/machine.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach-o/getsect.h>
#include <mach-o/ldsyms.h>
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <ptrauth.h>
#include <pthread/pthread_spis.h>
#include "context.h"


//
// Loader context, placed in a separate section to be mapped into the target process
//
__attribute__((section("__DATA,__boot_data"), used))
static LoaderContext context {};

//
// scoped release of a resource
//
template <class F>
class scope_exit {
public:
    explicit scope_exit(F fn) : fn_(std::move(fn)) {}
    ~scope_exit() { fn_(); }

    scope_exit(const scope_exit&) = delete;
    scope_exit& operator=(const scope_exit&) = delete;

private:
    F fn_;
};

//
// Map a memory region from the current process to the target process.
// This function uses mach_vm_remap to map the region into the target process with the same protection as in the current process.
// So we dont need mach_vm_allocate, mach_vm_write, mach_vm_protect, etc.
//
std::pair<mach_vm_address_t, mach_vm_address_t> vm_map(task_t task, mach_vm_address_t region_address, mach_vm_size_t* mapped_size) {
    //
    // Get the size of the region to be mapped
    //
    mach_vm_size_t region_size;
    vm_region_basic_info_data_64_t info;
    mach_msg_type_number_t info_count = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object_name;
    kern_return_t kr = mach_vm_region(mach_task_self(), &region_address, &region_size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &info_count, &object_name);
    if (kr != KERN_SUCCESS) {
        std::fprintf(stderr, "mach_vm_region failed: %s\n", mach_error_string(kr));
        return {};
    }
    
    mach_port_deallocate(mach_task_self(), object_name);

    //
    // Map the region into the target process
    //
    mach_vm_address_t target_address = 0;
    info.protection = VM_PROT_NONE;
    info.max_protection = VM_PROT_NONE;
    mach_vm_size_t target_size = (region_size + vm_page_size - 1) & ~(vm_page_size - 1);
    kr = mach_vm_remap(task, &target_address, target_size, 0, VM_FLAGS_RETURN_DATA_ADDR | VM_FLAGS_ANYWHERE, mach_task_self(), 
                  (mach_vm_address_t)region_address, false, &info.protection, &info.max_protection, VM_INHERIT_NONE);
    if (kr != KERN_SUCCESS) {
        std::fprintf(stderr, "mach_vm_remap failed: %s\n", mach_error_string(kr));
        return {};
    }

    *mapped_size = target_size;
    std::printf("protection: 0x%x, max_protection: 0x%x\n", info.protection, info.max_protection);

    return {target_address, region_address};
}

//
// Initialize the function table with the addresses of the functions to be used in the target process
//
void init_function_table(FunctionTable* functions, bool arm64e) {
    if (arm64e) {
        //
        // target is arn64e, use the original function pointers since this is also arm64e process
        //
        functions->dlopen = &::dlopen;
        functions->dlsym = &::dlsym;
        functions->mach_msg = &::mach_msg;
        functions->mach_port_allocate = &::mach_port_allocate;
        functions->mach_port_mod_refs = &::mach_port_mod_refs;
        functions->mach_task_self_ = &::mach_task_self_;
        functions->mach_thread_self = &::mach_thread_self;
        functions->pthread_create_from_mach_thread = &::pthread_create_from_mach_thread;
        functions->pthread_detach = &::pthread_detach;
        functions->pthread_self = &::pthread_self;
        functions->thread_terminate = &::thread_terminate;
    } else {
        //
        // strip signatures for non arm64e
        //
        functions->dlopen = reinterpret_cast<decltype(&::dlopen)>(
            ptrauth_strip(reinterpret_cast<void*>(&::dlopen), ptrauth_key_function_pointer)
        );
        functions->dlsym = reinterpret_cast<decltype(&::dlsym)>(
            ptrauth_strip(reinterpret_cast<void*>(&::dlsym), ptrauth_key_function_pointer)
        );
        functions->mach_msg = reinterpret_cast<decltype(&::mach_msg)>(
            ptrauth_strip(reinterpret_cast<void*>(&::mach_msg), ptrauth_key_function_pointer)
        );
        functions->mach_port_allocate = reinterpret_cast<decltype(&::mach_port_allocate)>(
            ptrauth_strip(reinterpret_cast<void*>(&::mach_port_allocate), ptrauth_key_function_pointer)
        );
        functions->mach_port_mod_refs = reinterpret_cast<decltype(&::mach_port_mod_refs)>(
            ptrauth_strip(reinterpret_cast<void*>(&::mach_port_mod_refs), ptrauth_key_function_pointer)
        );
        functions->mach_task_self_ = reinterpret_cast<decltype(&::mach_task_self_)>(
            ptrauth_strip(reinterpret_cast<void*>(&::mach_task_self_), ptrauth_key_function_pointer)
        );
        functions->mach_thread_self = reinterpret_cast<decltype(&::mach_thread_self)>(
            ptrauth_strip(reinterpret_cast<void*>(&::mach_thread_self), ptrauth_key_function_pointer)
        );
        functions->pthread_create_from_mach_thread = reinterpret_cast<decltype(&::pthread_create_from_mach_thread)>(
            ptrauth_strip(reinterpret_cast<void*>(&::pthread_create_from_mach_thread), ptrauth_key_function_pointer)
        );
        functions->pthread_detach = reinterpret_cast<decltype(&::pthread_detach)>(
            ptrauth_strip(reinterpret_cast<void*>(&::pthread_detach), ptrauth_key_function_pointer)
        );
        functions->pthread_self = reinterpret_cast<decltype(&::pthread_self)>(
            ptrauth_strip(reinterpret_cast<void*>(&::pthread_self), ptrauth_key_function_pointer)
        );
        functions->thread_terminate = reinterpret_cast<decltype(&::thread_terminate)>(
            ptrauth_strip(reinterpret_cast<void*>(&::thread_terminate), ptrauth_key_function_pointer)
        );
    }
}

bool is_arm64e(pid_t pid) {
    proc_archinfo info{};

    if (proc_pidinfo(pid, PROC_PIDARCHINFO, 0, &info, sizeof(info)) == sizeof(info)) {
        auto subtype = info.p_cpusubtype & ~CPU_SUBTYPE_MASK;
        return subtype == CPU_SUBTYPE_ARM64E;
    }

    return false;
}

int main(int argc, char** argv) {
    if (argc < 1) {
        std::fprintf(stderr, "Usage: %s\n", argv[0]);
        return 1;
    }

    // pid_t pid = getpid();
    pid_t pid = std::strtol(argv[1], nullptr, 10);

    task_t task;
    kern_return_t kr = task_for_pid(mach_task_self(), pid, &task);
    if (kr != KERN_SUCCESS) {
        std::fprintf(stderr, "task_for_pid failed: %s\n", mach_error_string(kr));
        return 1;
    }
    scope_exit release_task([&] {
        mach_port_deallocate(mach_task_self(), task);
    });

    //
    // Get base address of the boot_payload.dylib.
    //
    Dl_info info;
    dladdr((void*)&boot_loader, &info);
    const auto image_base = reinterpret_cast<uintptr_t>(info.dli_fbase);
    //
    // Map the boot_payload.dylib into the target process
    // Use dynamic library instead of section to ensure proper protection in the target process.
    // The section is mapped with VM_PROT_READ | VM_PROT_WRITE, which is not executable.
    //
    mach_vm_size_t boot_code_size = 0;
    auto [boot_code, boot_code_local] = vm_map(task, image_base, &boot_code_size);
    if (boot_code == 0) {
        std::fprintf(stderr, "Failed to map boot_code\n");
        return 1;
    }
    scope_exit release_boot_code([&] {
        mach_vm_deallocate(task, boot_code, boot_code_size);
    });

    //
    // Map the __DATA,__boot_data section into the target process
    //
    unsigned long segment_size = 0;
    const uint8_t* segment_address = getsectiondata(&_mh_execute_header, "__DATA", "__boot_data", &segment_size);
    if (segment_address == nullptr || segment_size == 0) {
        std::fprintf(stderr, "could not find %s,%s\n", "__DATA", "__boot_data");
        return 0;
    }

    mach_vm_size_t boot_data_size = 0;
    auto [boot_data, boot_data_local] = vm_map(task, (mach_vm_address_t)segment_address, &boot_data_size);
    if (boot_data == 0) {
        std::fprintf(stderr, "Failed to map __DATA,__boot_data\n");
        return 1;
    }
    scope_exit release_boot_data([&] {
        mach_vm_deallocate(task, boot_data, boot_data_size);
    });

    std::printf("Mapped boot_code at 0x%llx\n", boot_code);
    std::printf("Mapped boot_data at 0x%llx\n", boot_data);

    //
    // Do not sign function pointers for non arm64e
    //
    bool arm64e = is_arm64e(pid);

    //
    // Now we have mapped the boot_payload.dylib and the __DATA,__boot_data section into the target process.
    // And also accessible from the current process. Now we can initialize the loader context for the target.
    //
    init_function_table(&context.functions, arm64e);
    uintptr_t raw_boot_loader_pthread = boot_code
                                      + reinterpret_cast<uintptr_t>(ptrauth_strip(reinterpret_cast<void*>(&boot_loader_pthread), ptrauth_key_function_pointer))
                                      - boot_code_local;
    void* signed_boot_loader_pthread = arm64e
                                       ? ptrauth_sign_unauthenticated(reinterpret_cast<void*>(raw_boot_loader_pthread), ptrauth_key_process_independent_code, 0)
                                       : reinterpret_cast<void*>(raw_boot_loader_pthread);

    context.boot_loader_pthread = reinterpret_cast<BootLoaderPthread>(signed_boot_loader_pthread);
    std::strncpy(context.dylib_path, "./payload.dylib", sizeof(context.dylib_path) - 1);
    std::strncpy(context.function_name, "test", sizeof(context.function_name) - 1);
    context.result = 0;

    //
    // In the sthread state with pc and stack by setting the program counter to the boot_loader
    // function, and the stack pointer to the stack_storage in the loader context.
    //
    arm_thread_state64_t state{};
    uintptr_t raw_pc = boot_code
                     + reinterpret_cast<uintptr_t>(ptrauth_strip(reinterpret_cast<void*>(&boot_loader), ptrauth_key_function_pointer))
                     - boot_code_local;
    void* signed_pc = ptrauth_sign_unauthenticated(reinterpret_cast<void*>(raw_pc), ptrauth_key_process_independent_code, ptrauth_string_discriminator("pc"));
    arm_thread_state64_set_pc_presigned_fptr(state, signed_pc);
    arm_thread_state64_set_sp(state, reinterpret_cast<void*>(boot_data + (reinterpret_cast<uintptr_t>(&context.stack_storage) + 0x3f80) - boot_data_local));

    //
    // Use thread_convert_thread_state to convert the thread state from the current process to the target process.
    // Note - we do not support arm64e.
    //
    thread_act_array_t act_list = nullptr;
    mach_msg_type_number_t act_listCnt = 0;
    kr = task_threads(task, &act_list, &act_listCnt);
    if (kr != KERN_SUCCESS || act_listCnt == 0) {
        std::fprintf(stderr, "task_threads failed: %s\n", mach_error_string(kr));
        return 1;
    }

    scope_exit release_act_list([&] {
        for (mach_msg_type_number_t i = 0; i < act_listCnt; ++i) {
            mach_port_deallocate(mach_task_self(), act_list[i]);
        }
        vm_deallocate(task, reinterpret_cast<vm_address_t>(act_list), act_listCnt * sizeof(thread_act_t));
    });

    auto state_count = ARM_THREAD_STATE64_COUNT;
    kr = thread_convert_thread_state(act_list[0], 2, ARM_THREAD_STATE64, (thread_state_t)&state, state_count, (thread_state_t)&state, &state_count);
    if (kr != KERN_SUCCESS) {
        std::fprintf(stderr, "thread_convert_thread_state failed: %s\n", mach_error_string(kr));
        return 1;
    }

    //
    // Set the first argument of the boot_loader function to the address of the loader context in the target process.
    //
    state.__x[0] = boot_data + reinterpret_cast<uintptr_t>(&context) - boot_data_local;

    //
    // Create a new thread in the target process
    //
    thread_act_t thread_act = THR_ACT_NULL;
    kr = thread_create_running(task, ARM_THREAD_STATE64, (thread_state_t)&state, state_count, &thread_act);
    if (kr != KERN_SUCCESS) {
        std::fprintf(stderr, "thread_create_running failed: %s\n", mach_error_string(kr));
        return 1;
    }

    scope_exit release_thread([&] {
        mach_port_deallocate(task, thread_act);
    });

    //
    // Wait for the thread termination
    //
    dispatch_queue_t queue = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
    dispatch_semaphore_t done = dispatch_semaphore_create(0);

    dispatch_source_t source = dispatch_source_create(DISPATCH_SOURCE_TYPE_MACH_SEND, thread_act, DISPATCH_MACH_SEND_DEAD, queue);
    if (!source) {
        std::fprintf(stderr, "dispatch_source_create failed\n");
        return 1;
    }
    scope_exit release_source([&] {
        dispatch_source_cancel(source);
        dispatch_release(source);
    });

    dispatch_source_set_event_handler(source, ^{
        std::printf("Thread terminated\n");
        dispatch_source_cancel(source);
    });

    dispatch_source_set_cancel_handler(source, ^{
        dispatch_semaphore_signal(done);
    });
    
    dispatch_resume(source);

    dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);

    std::printf("Boot loader finished with result: %d\n", context.result);

    return 0;
}
