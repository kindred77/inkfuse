#include "exec/InterruptableJob.h"
#include <stdexcept>
#include <system_error>
#include <windows.h>

namespace inkfuse {
namespace {
[[noreturn]] void fail(const char* what) {
   throw std::system_error(GetLastError(), std::system_category(), what);
}
struct Handle {
   HANDLE value;
   ~Handle() { if (value) CloseHandle(value); }
};
}

InterruptableJob::InterruptableJob() : cancel_event(CreateEventW(nullptr, TRUE, FALSE, nullptr)) {
   if (!cancel_event) fail("CreateEvent");
}

InterruptableJob::~InterruptableJob() noexcept(false) {
   CloseHandle(cancel_event);
}

void InterruptableJob::interrupt() {
   SetEvent(cancel_event);
}

void InterruptableJob::registerProcess(void* handle) {
   process = handle;
}

InterruptableJob::Change InterruptableJob::awaitChange() {
   HANDLE handles[] = {cancel_event, process};
   auto status = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
   if (status == WAIT_FAILED) fail("WaitForMultipleObjects");
   result = status == WAIT_OBJECT_0 ? Change::Interrupted : Change::JobDone;
   return *result;
}

InterruptableJob::Change InterruptableJob::getResult() const {
   return result.value();
}

// Invoke GCC directly. Its cc1, assembler and linker must stop with the driver.
int Command::runShell(const std::string& command, InterruptableJob& interrupt) {
   Handle job{CreateJobObjectW(nullptr, nullptr)};
   if (!job.value) fail("CreateJobObject");
   JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
   limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
   if (!SetInformationJobObject(job.value, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
      fail("SetInformationJobObject");

   STARTUPINFOA startup{};
   startup.cb = sizeof(startup);
   PROCESS_INFORMATION info{};
   auto args = command;
   if (!CreateProcessA(INKFUSE_CC, args.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED | CREATE_NO_WINDOW,
                       nullptr, nullptr, &startup, &info))
      fail("Start JIT compiler");
   Handle process{info.hProcess}, thread{info.hThread};
   if (!AssignProcessToJobObject(job.value, process.value)) {
      auto error = GetLastError();
      TerminateProcess(process.value, 1);
      throw std::system_error(error, std::system_category(), "AssignProcessToJobObject");
   }
   interrupt.registerProcess(process.value);
   if (ResumeThread(thread.value) == DWORD(-1)) fail("ResumeThread");
   if (interrupt.awaitChange() == InterruptableJob::Change::Interrupted) {
      TerminateJobObject(job.value, 1);
      WaitForSingleObject(process.value, INFINITE);
      return 1;
   }
   DWORD code;
   if (!GetExitCodeProcess(process.value, &code)) fail("GetExitCodeProcess");
   return static_cast<int>(code);
}
}
