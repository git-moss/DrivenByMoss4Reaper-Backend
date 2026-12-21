// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_JAVAPROCESS_H_
#define _DBM_JAVAPROCESS_H_

#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "ChildProcess.h"
#include "JavaBackend.h"
#include "Protocol.h"


/**
 * Runs the Java side in its own process. Therefore, it cannot be affected by plugins which are running in the Reaper
 * process, e.g. if they replace signal handlers or start their own Java Virtual Machine.
 *
 * The main thread never waits for the process except when Reaper is closed and, for a short time, when a project is
 * saved. A 2nd thread sends all messages, including the received MIDI messages, and a 3rd one receives and executes the
 * ones from Java.
 */
class JavaProcess : public JavaBackend
{
public:
	explicit JavaProcess(bool enableDebug);
	JavaProcess(const JavaProcess&) = delete;
	JavaProcess& operator=(const JavaProcess&) = delete;
	JavaProcess(JavaProcess&&) = delete;
	JavaProcess& operator=(JavaProcess&&) = delete;
	~JavaProcess() override;

	void Init();

	bool IsRunning() const noexcept override
	{
		return this->isRunning;
	}

	const std::string& GetJavaHomePath() const noexcept override
	{
		return this->javaHomePath;
	}

	bool CheckConnection() override;

	bool IsFetchingMIDI() const noexcept override
	{
		return true;
	}

	void StartInfrastructure() override;
	void ShutdownControllers() override;
	void RestartControllers() override;

	void DisplayWindow() override;
	void DisplayProjectWindow() override;
	void DisplayParameterWindow() override;

	void UpdateModel(const std::string& data) override;
	void OnMIDIEvent(int deviceID, const unsigned char* message, int size) override;

	void SetDefaultDocumentSettings() override;
	std::string GetFormattedDocumentSettings() override;
	void SetFormattedDocumentSettings(const std::string& data) override;

private:
	using Buffer = std::vector<std::uint8_t>;

	const bool debug;
	std::string javaHomePath;
	std::string logFile;
	bool wasRestarted{ false };

	ChildProcess process;
	bool isRunning{ false };
	// Set by the receiver thread, handled in the main thread
	std::atomic<bool> isConnectionLost{ false };
	// The process did answer, therefore Java and the JAR files are available
	std::atomic<bool> isConnected{ false };
	// All controllers are started
	std::atomic<bool> isInfrastructureStarted{ false };
	// A request was not answered in time, do not block the main thread again till the process answers
	std::atomic<bool> isResponding{ true };
	bool isShutdown{ false };

	std::thread sender;
	std::thread receiver;

	std::mutex sendMutex;
	std::condition_variable sendCondition;
	std::deque<Buffer> sendQueue;
	size_t sendQueueSize{ 0 };
	bool isStopping{ false };

	std::mutex responseMutex;
	std::condition_variable responseCondition;
	std::int32_t requestCounter{ 0 };
	std::int32_t openRequest{ 0 };
	bool hasResponse{ false };
	Buffer response;

	// The last known settings, necessary if the process does not answer or gets restarted
	std::string documentSettings;

	bool Start();
	void Stop(int timeout);

	void Send(ProcessProtocol::MessageWriter& message);
	void Send(ProcessProtocol::MessageType type);
	bool Request(ProcessProtocol::MessageType type, int timeout, Buffer& result);

	void SendMessages();
	void ReceiveMessages();
	void HandleMessage(ProcessProtocol::MessageType type, std::int32_t request, Buffer& data);
	void SendDevices(std::int32_t request, const std::map<int, std::string>& devices);
	void SendResult(std::int32_t request, bool result);
};

#endif /* _DBM_JAVAPROCESS_H_ */
