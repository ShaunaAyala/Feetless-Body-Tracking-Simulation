#include "shauna/fbt/simulation/driver/helper.h"

#include "shauna/fbt/simulation/core/log.h"

#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace std::chrono_literals;

namespace shauna::fbt::simulation
{
#ifdef _WIN32
helper::~helper()
{
	if (process)
		CloseHandle(process);
}

bool helper::running()
{
	if (process and WaitForSingleObject(process, 0) != WAIT_TIMEOUT)
	{
		DWORD code = 1;
		obeyed = GetExitCodeProcess(process, &code) and code == 0;
		CloseHandle(process);
		process = nullptr;
	}
	return process;
}

bool helper::start()
{
	STARTUPINFOW startup{};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION info{};
	std::wstring command = L"\"" + path.wstring() + L"\" " + std::to_wstring(GetCurrentProcessId());
	if (not CreateProcessW(path.c_str(), command.data(), nullptr, nullptr, false, CREATE_NO_WINDOW, nullptr, path.parent_path().c_str(), &startup, &info))
		return false;
	CloseHandle(info.hThread);
	process = info.hProcess;
	return true;
}
#else
helper::~helper()
{
	running();
}

bool helper::running()
{
	int status = 0;
	if (const pid_t ended = process ? waitpid(process, &status, WNOHANG) : 0; ended != 0)
	{
		process = 0;
		obeyed = ended > 0 and WIFEXITED(status) and WEXITSTATUS(status) == 0;
	}
	return process;
}

bool helper::start()
{
	std::error_code ec;
	std::filesystem::permissions(path, std::filesystem::perms::owner_exec, std::filesystem::perm_options::add, ec);

	posix_spawn_file_actions_t files;
	posix_spawnattr_t attributes;
	posix_spawn_file_actions_init(&files);
	posix_spawnattr_init(&attributes);
	posix_spawn_file_actions_addclosefrom_np(&files, STDERR_FILENO + 1);
	sigset_t none;
	sigemptyset(&none);
	posix_spawnattr_setsigmask(&attributes, &none);
	posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK);
	std::string file = path.string();
	std::string own_id = std::to_string(getpid());
	char * arguments[] = {file.data(), own_id.data(), nullptr};
	pid_t pid = 0;
	const bool done = posix_spawn(&pid, file.c_str(), &files, &attributes, arguments, environ) == 0;
	posix_spawnattr_destroy(&attributes);
	posix_spawn_file_actions_destroy(&files);
	if (done)
		process = pid;
	return done;
}
#endif

void helper::keep(bool wanted)
{
	const bool was_running = process;
	if (running())
		return;
	const auto now = clock::now();
	if (not wanted)
	{
		next_start = {};
		delay = 5s;
		missing = false;
		return;
	}
	if (was_running and not obeyed)
	{
		log_warning("driver.program_closed", name);
		next_start = now + delay;
		delay = std::min(delay * 2, std::chrono::seconds(5min));
	}
	if (now < next_start or missing)
		return;
	std::error_code ec;
	if (not std::filesystem::exists(path, ec) or not start())
	{
		missing = true;
		log_warning("driver.program_missing", name);
	}
}
}
