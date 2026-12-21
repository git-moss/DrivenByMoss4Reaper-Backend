// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_CHILDPROCESS_H_
#define _DBM_CHILDPROCESS_H_

#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/types.h>
#endif


/**
 * Starts and stops a process and exchanges data with it. This is the only class which is different for Windows and
 * MacOS/Linux.
 *
 * The process receives the data on its standard input. The standard output cannot be used for the other direction since
 * the Java Virtual Machine and native libraries might print something to it, therefore it is written to the log file:
 * - Windows: the name of a pipe is added as the last argument, to which the process must send its data
 * - MacOS/Linux: the standard input is a socket which is used in both directions
 */
class ChildProcess
{
public:
	// Paths on Windows can contain all Unicode characters
#ifdef _WIN32
	using PathString = std::wstring;
#else
	using PathString = std::string;
#endif

	ChildProcess() = default;
	ChildProcess(const ChildProcess&) = delete;
	ChildProcess& operator=(const ChildProcess&) = delete;
	ChildProcess(ChildProcess&&) = delete;
	ChildProcess& operator=(ChildProcess&&) = delete;
	~ChildProcess();

	/**
	 * Start the process.
	 *
	 * @param executable The full path of the executable
	 * @param arguments The arguments without the executable. On Windows the name of the pipe is added
	 * @param workingDirectory The working directory of the process, the one of Reaper is not changed
	 * @param logFile The file to which the error output is written, gets overwritten
	 * @return Empty on success otherwise the error message
	 */
	std::string Start(const PathString& executable, const std::vector<PathString>& arguments, const PathString& workingDirectory, const PathString& logFile);

	/**
	 * Read data from the process. Blocks till all data is available. Only to be called from one thread.
	 *
	 * @param data Where to store the data
	 * @param size The number of bytes to read
	 * @return False if the connection is closed
	 */
	bool Read(void* data, size_t size) noexcept;

	/**
	 * Write data to the process. Blocks till all data is written. Only to be called from one thread.
	 *
	 * @param data The data to write
	 * @param size The number of bytes to write
	 * @return False if the connection is closed
	 */
	bool Write(const void* data, size_t size) noexcept;

	/** Signals the process that there will be no more data. Must be called from the same thread as Write. */
	void CloseWrite() noexcept;

	/**
	 * Wait till the process has ended.
	 *
	 * @param milliseconds The maximum time to wait
	 * @return True if the process has ended
	 */
	bool WaitForExit(int milliseconds) noexcept;

	/** Ends the process immediately. All blocked reads and writes return. */
	void Kill() noexcept;

	/** Release all resources. No thread is allowed to use this class anymore. */
	void Release() noexcept;

	/** Allow the process to put its windows in front of the ones of Reaper. */
	void AllowForeground() const noexcept;

	/**
	 * Get the exit code. Only valid if the process has ended.
	 *
	 * @return The exit code, negative if it was ended by a signal (MacOS/Linux)
	 */
	int GetExitCode() const noexcept
	{
		return this->exitCode;
	}

private:
	int exitCode{ 0 };

#ifdef _WIN32
	HANDLE process{ nullptr };
	HANDLE job{ nullptr };
	HANDLE readHandle{ nullptr };
	HANDLE readEvent{ nullptr };
	HANDLE writeHandle{ nullptr };
	DWORD processID{ 0 };
	bool isReadConnected{ false };

	bool WaitForConnection() noexcept;
#else
	pid_t processID{ -1 };
	int connection{ -1 };
	bool hasExited{ false };
#endif
};

#endif /* _DBM_CHILDPROCESS_H_ */
