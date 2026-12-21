// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include "ChildProcess.h"

#include <algorithm>
#include <array>
#include <atomic>

#include "CodeAnalysis.h"
#include "WrapperGSL.h"

#ifndef _WIN32
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <thread>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif


/**
 * Destructor.
 */
ChildProcess::~ChildProcess()
{
	this->Release();
}


#ifdef _WIN32


namespace
{
	/**
	 * Closes the handle when it goes out of scope.
	 */
	class ScopedHandle
	{
	public:
		HANDLE handle{ nullptr };

		ScopedHandle() = default;
		ScopedHandle(const ScopedHandle&) = delete;
		ScopedHandle& operator=(const ScopedHandle&) = delete;
		ScopedHandle(ScopedHandle&&) = delete;
		ScopedHandle& operator=(ScopedHandle&&) = delete;

		~ScopedHandle()
		{
			if (this->handle != nullptr && this->handle != INVALID_HANDLE_VALUE)
				CloseHandle(this->handle);
		}

		HANDLE Take() noexcept
		{
			HANDLE result = this->handle;
			this->handle = nullptr;
			return result;
		}
	};


	/**
	 * Add an argument to the command line. Uses the rules of the Microsoft C runtime.
	 */
	void AppendArgument(std::wstring& commandLine, const std::wstring& argument)
	{
		if (!commandLine.empty())
			commandLine += L' ';
		commandLine += L'"';
		size_t backslashes = 0;
		for (const wchar_t c : argument)
		{
			if (c == L'\\')
			{
				backslashes++;
				continue;
			}
			// Backslashes must only be doubled if they are followed by a quote
			commandLine.append(c == L'"' ? backslashes * 2 + 1 : backslashes, L'\\');
			backslashes = 0;
			commandLine += c;
		}
		commandLine.append(backslashes * 2, L'\\');
		commandLine += L'"';
	}


	std::string FormatError(const char* text)
	{
		return std::string(text) + " Error code: " + std::to_string(GetLastError());
	}


	/**
	 * Closes the handle if it is set and resets it.
	 */
	void CloseAndReset(HANDLE& handle) noexcept
	{
		if (handle != nullptr)
			CloseHandle(handle);
		handle = nullptr;
	}
}


std::string ChildProcess::Start(const PathString& executable, const std::vector<PathString>& arguments, const PathString& workingDirectory, const PathString& logFile)
{
	this->Release();

	ScopedHandle childIn;
	ScopedHandle parentOut;
	if (!CreatePipe(&childIn.handle, &parentOut.handle, nullptr, 65536))
		return FormatError("Could not create pipe.");

	// The name must be unique, also if several instances of Reaper are running or the process is restarted
	static std::atomic<int> counter{ 0 };
	const std::wstring pipeName = L"\\\\.\\pipe\\DrivenByMoss4Reaper-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(++counter);
	ScopedHandle parentIn;
	parentIn.handle = CreateNamedPipeW(pipeName.c_str(), PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 65536, 65536, 0, nullptr);
	ScopedHandle event;
	event.handle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if (parentIn.handle == INVALID_HANDLE_VALUE || event.handle == nullptr)
		return FormatError("Could not create named pipe.");

	SECURITY_ATTRIBUTES inheritable{ sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE };
	ScopedHandle childError;
	childError.handle = CreateFileW(logFile.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (childError.handle == INVALID_HANDLE_VALUE)
		childError.handle = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable, OPEN_EXISTING, 0, nullptr);

	// Only the handles for the standard streams are inherited and not other ones which are used by Reaper or plugins
	std::array<HANDLE, 2> inherited{ childIn.handle, childError.handle };
	for (HANDLE handle : inherited)
		SetHandleInformation(handle, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);

	SIZE_T attributeSize = 0;
	InitializeProcThreadAttributeList(nullptr, 1, 0, &attributeSize);
	std::vector<unsigned char> attributeBuffer(attributeSize);
	// The Windows API requires the buffer as an attribute list
	DISABLE_WARNING_REINTERPRET_CAST
	LPPROC_THREAD_ATTRIBUTE_LIST attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeBuffer.data());
	if (attributes == nullptr || !InitializeProcThreadAttributeList(attributes, 1, 0, &attributeSize))
		return FormatError("Could not create process attributes.");

	STARTUPINFOEXW startupInfo{};
	startupInfo.StartupInfo.cb = sizeof(STARTUPINFOEXW);
	startupInfo.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	startupInfo.StartupInfo.hStdInput = childIn.handle;
	startupInfo.StartupInfo.hStdOutput = childError.handle;
	startupInfo.StartupInfo.hStdError = childError.handle;
	startupInfo.lpAttributeList = attributes;

	std::wstring commandLine;
	AppendArgument(commandLine, executable);
	for (const std::wstring& argument : arguments)
		AppendArgument(commandLine, argument);
	AppendArgument(commandLine, pipeName);

	PROCESS_INFORMATION info{};
	std::string error;
	if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited.data(), sizeof(inherited), nullptr, nullptr))
		error = FormatError("Could not set process attributes.");
	else if (!CreateProcessW(executable.c_str(), &commandLine.front(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, nullptr, workingDirectory.c_str(), &startupInfo.StartupInfo, &info))
		error = FormatError("Could not create process.");
	DeleteProcThreadAttributeList(attributes);
	if (!error.empty())
		return error;

	// Windows ends all processes of the job if its last handle gets closed. This happens as well if Reaper crashes.
	// It is only an additional safety, the process already ends itself if the pipes are closed
	this->job = CreateJobObjectW(nullptr, nullptr);
	if (this->job != nullptr && info.hProcess != nullptr)
	{
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
		// Programs which are started from Java (e.g. to display the manual) are not affected
		limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
		SetInformationJobObject(this->job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
		AssignProcessToJobObject(this->job, info.hProcess);
	}
	if (info.hThread != nullptr)
	{
		ResumeThread(info.hThread);
		CloseHandle(info.hThread);
	}

	this->process = info.hProcess;
	this->processID = info.dwProcessId;
	this->readHandle = parentIn.Take();
	this->readEvent = event.Take();
	this->isReadConnected = false;
	this->writeHandle = parentOut.Take();
	return std::string{};
}


bool ChildProcess::WaitForConnection() noexcept
{
	OVERLAPPED overlapped{};
	overlapped.hEvent = this->readEvent;
	if (ConnectNamedPipe(this->readHandle, &overlapped))
		return true;
	const DWORD error = GetLastError();
	if (error == ERROR_PIPE_CONNECTED)
		return true;
	if (error != ERROR_IO_PENDING)
		return false;

	// The process might end before it connects, e.g. if files are missing
	const std::array<HANDLE, 2> handles{ this->readEvent, this->process };
	DWORD count = 0;
	if (WaitForMultipleObjects(2, handles.data(), FALSE, INFINITE) == WAIT_OBJECT_0)
		return GetOverlappedResult(this->readHandle, &overlapped, &count, FALSE) != 0;
	CancelIo(this->readHandle);
	GetOverlappedResult(this->readHandle, &overlapped, &count, TRUE);
	return false;
}


bool ChildProcess::Read(void* data, size_t size) noexcept
{
	if (!this->isReadConnected)
	{
		if (!this->WaitForConnection())
			return false;
		this->isReadConnected = true;
	}

	char* position = static_cast<char*>(data);
	while (size > 0)
	{
		OVERLAPPED overlapped{};
		overlapped.hEvent = this->readEvent;
		DWORD count = 0;
		if (!ReadFile(this->readHandle, position, static_cast<DWORD>(std::min<size_t>(size, 1 << 20)), nullptr, &overlapped) && GetLastError() != ERROR_IO_PENDING)
			return false;
		// Fails if the process has ended
		if (!GetOverlappedResult(this->readHandle, &overlapped, &count, TRUE))
			return false;
		// Raw buffer of the Windows API
		DISABLE_WARNING_NO_POINTER_ARITHMETIC
		position += count;
		size -= count;
	}
	return true;
}


bool ChildProcess::Write(const void* data, size_t size) noexcept
{
	const char* position = static_cast<const char*>(data);
	while (size > 0)
	{
		DWORD count = 0;
		if (!WriteFile(this->writeHandle, position, static_cast<DWORD>(std::min<size_t>(size, 1 << 20)), &count, nullptr))
			return false;
		// Raw buffer of the Windows API
		DISABLE_WARNING_NO_POINTER_ARITHMETIC
		position += count;
		size -= count;
	}
	return true;
}


void ChildProcess::CloseWrite() noexcept
{
	if (this->writeHandle == nullptr)
		return;
	CloseHandle(this->writeHandle);
	this->writeHandle = nullptr;
}


bool ChildProcess::WaitForExit(int milliseconds) noexcept
{
	if (this->process == nullptr)
		return true;
	if (WaitForSingleObject(this->process, milliseconds) != WAIT_OBJECT_0)
		return false;
	DWORD code = 0;
	if (GetExitCodeProcess(this->process, &code))
		this->exitCode = gsl::narrow_cast<int>(code);
	return true;
}


void ChildProcess::Kill() noexcept
{
	if (this->process != nullptr)
		TerminateProcess(this->process, 1);
}


void ChildProcess::Release() noexcept
{
	this->CloseWrite();
	// Ends the process if it is still running
	CloseAndReset(this->job);
	CloseAndReset(this->process);
	CloseAndReset(this->readHandle);
	CloseAndReset(this->readEvent);
}


void ChildProcess::AllowForeground() const noexcept
{
	if (this->process != nullptr)
		AllowSetForegroundWindow(this->processID);
}


#else


std::string ChildProcess::Start(const PathString& executable, const std::vector<PathString>& arguments, const PathString& workingDirectory, const PathString& logFile)
{
	this->Release();

	// The executable bit might get lost if the files are copied manually
	struct stat status {};
	if (stat(executable.c_str(), &status) != 0)
		return executable + ": " + std::strerror(errno);
	if (access(executable.c_str(), X_OK) != 0)
		chmod(executable.c_str(), status.st_mode | S_IXUSR);

	// In contrast to pipes, sockets do not trigger a SIGPIPE signal (which would end Reaper) if the process is gone
	int sockets[2]{ -1, -1 };
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) != 0)
		return std::string("Could not create sockets: ") + std::strerror(errno);
	for (const int s : sockets)
		fcntl(s, F_SETFD, FD_CLOEXEC);
#ifdef __APPLE__
	const int isActive = 1;
	setsockopt(sockets[0], SOL_SOCKET, SO_NOSIGPIPE, &isActive, sizeof(isActive));
#endif

	int errorFile = open(logFile.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (errorFile < 0)
		errorFile = open("/dev/null", O_WRONLY | O_CLOEXEC);

	// Everything must be prepared before the fork. Between fork and exec only async-signal-safe functions are allowed
	// since other threads might currently hold a lock, e.g. the one of the memory allocation
	std::vector<char*> argv;
	argv.push_back(const_cast<char*>(executable.c_str()));
	for (const std::string& argument : arguments)
		argv.push_back(const_cast<char*>(argument.c_str()));
	argv.push_back(nullptr);

	int maxFiles = 1024;
	struct rlimit limit {};
	if (getrlimit(RLIMIT_NOFILE, &limit) == 0)
		maxFiles = static_cast<int>(std::min<rlim_t>(limit.rlim_cur, 65536));

	const pid_t pid = fork();
	if (pid == 0)
	{
		// The signal mask and ignored signals are inherited
		sigset_t noSignals;
		sigemptyset(&noSignals);
		sigprocmask(SIG_SETMASK, &noSignals, nullptr);
		for (const int s : { SIGPIPE, SIGCHLD, SIGHUP, SIGINT, SIGQUIT, SIGTERM })
			signal(s, SIG_DFL);

		// The socket is used in both directions. The standard output is written to the log file
		if (dup2(sockets[1], STDIN_FILENO) < 0 || dup2(errorFile, STDOUT_FILENO) < 0 || dup2(errorFile, STDERR_FILENO) < 0)
			_exit(126);
		// Do not keep files, devices or network connections of Reaper and the plugins open
		for (int file = STDERR_FILENO + 1; file < maxFiles; file++)
			close(file);
		if (chdir(workingDirectory.c_str()) != 0)
			_exit(126);
		execv(argv[0], argv.data());
		_exit(127);
	}

	const int forkError = errno;
	close(sockets[1]);
	if (errorFile >= 0)
		close(errorFile);
	if (pid < 0)
	{
		close(sockets[0]);
		return std::string("Could not create process: ") + std::strerror(forkError);
	}

	this->connection = sockets[0];
	this->processID = pid;
	this->hasExited = false;
	this->exitCode = 0;
	return std::string{};
}


bool ChildProcess::Read(void* data, size_t size) noexcept
{
	char* position = static_cast<char*>(data);
	while (size > 0)
	{
		const ssize_t count = recv(this->connection, position, size, 0);
		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
			return false;
		position += count;
		size -= static_cast<size_t>(count);
	}
	return true;
}


bool ChildProcess::Write(const void* data, size_t size) noexcept
{
#ifdef MSG_NOSIGNAL
	const int flags = MSG_NOSIGNAL;
#else
	const int flags = 0;
#endif
	const char* position = static_cast<const char*>(data);
	while (size > 0)
	{
		const ssize_t count = send(this->connection, position, size, flags);
		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0)
			return false;
		position += count;
		size -= static_cast<size_t>(count);
	}
	return true;
}


void ChildProcess::CloseWrite() noexcept
{
	if (this->connection >= 0)
		shutdown(this->connection, SHUT_WR);
}


bool ChildProcess::WaitForExit(int milliseconds) noexcept
{
	if (this->processID <= 0 || this->hasExited)
		return true;

	const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
	while (true)
	{
		int status = 0;
		const pid_t result = waitpid(this->processID, &status, WNOHANG);
		if (result == this->processID)
		{
			this->exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
			this->hasExited = true;
			return true;
		}
		// Somebody else in the Reaper process already removed the ended process
		if (result < 0 && errno != EINTR)
		{
			this->hasExited = true;
			return true;
		}
		if (std::chrono::steady_clock::now() >= end)
			return false;
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
}


void ChildProcess::Kill() noexcept
{
	if (this->processID > 0 && !this->hasExited)
		kill(this->processID, SIGKILL);
	if (this->connection >= 0)
		shutdown(this->connection, SHUT_RDWR);
}


void ChildProcess::Release() noexcept
{
	if (!this->WaitForExit(0))
	{
		this->Kill();
		this->WaitForExit(1000);
	}
	this->processID = -1;

	if (this->connection >= 0)
		close(this->connection);
	this->connection = -1;
}


void ChildProcess::AllowForeground() const noexcept
{
	// Not necessary
}


#endif
