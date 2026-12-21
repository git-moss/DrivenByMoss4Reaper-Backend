// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include <algorithm>
#include <array>
#include <chrono>

#ifndef _WIN32
#include <dlfcn.h>
#endif

#include "BackendFunctions.h"
#include "CodeAnalysis.h"
#include "JavaProcess.h"
#include "ReaDebug.h"
#include "ReaperUtils.h"
#include "WrapperGSL.h"

using ProcessProtocol::MessageReader;
using ProcessProtocol::MessageType;
using ProcessProtocol::MessageWriter;

namespace
{
	using PathString = ChildProcess::PathString;

	// The time to wait for the process in milliseconds
	constexpr int TIMEOUT_SHUTDOWN{ 5000 };
	constexpr int TIMEOUT_EXIT{ 2000 };
	constexpr int TIMEOUT_DOCUMENT_SETTINGS{ 500 };

	// The interval in which received MIDI messages are forwarded
	constexpr std::chrono::milliseconds MIDI_INTERVAL{ 2 };

	// If there is more data waiting, the process does not read it anymore
	constexpr size_t MAX_SEND_QUEUE_SIZE{ 64 * 1024 * 1024 };

#ifdef _WIN32
	const PathString EXTENSION_NAME{ L"reaper_drivenbymoss.dll" };
	const PathString JAVA_EXECUTABLE{ L"\\bin\\javaw.exe" };

	PathString ToPath(const std::string& text)
	{
		const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), gsl::narrow_cast<int>(text.size()), nullptr, 0);
		PathString result(size, L'\0');
		if (size > 0)
			MultiByteToWideChar(CP_UTF8, 0, text.c_str(), gsl::narrow_cast<int>(text.size()), &result.front(), size);
		return result;
	}

	std::string ToUTF8(const PathString& text)
	{
		const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), gsl::narrow_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
		std::string result(size, '\0');
		if (size > 0)
			WideCharToMultiByte(CP_UTF8, 0, text.c_str(), gsl::narrow_cast<int>(text.size()), &result.front(), size, nullptr, nullptr);
		return result;
	}
#else
	const PathString JAVA_EXECUTABLE{ "/bin/java" };

	const PathString& ToPath(const std::string& text)
	{
		return text;
	}

	const std::string& ToUTF8(const PathString& text)
	{
		return text;
	}
#endif


	/**
	 * Get the folder in which the extension is located.
	 *
	 * @return The folder including the last path separator or empty if it could not be retrieved
	 */
	PathString GetExtensionFolder()
	{
#ifdef _WIN32
		HMODULE module = nullptr;
		DISABLE_WARNING_REINTERPRET_CAST
		if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&GetExtensionFolder), &module))
			return PathString{};
		PathString path(32768, L'\0');
		path.resize(GetModuleFileNameW(module, &path.front(), gsl::narrow_cast<DWORD>(path.size())));
		const size_t pos = path.find_last_of(L"\\/");
#else
		Dl_info info{};
		DISABLE_WARNING_REINTERPRET_CAST
		if (dladdr(reinterpret_cast<void*>(&GetExtensionFolder), &info) == 0 || info.dli_fname == nullptr)
			return PathString{};
		const PathString path{ info.dli_fname };
		const size_t pos = path.find_last_of('/');
#endif
		return pos == PathString::npos ? PathString{} : path.substr(0, pos + 1);
	}
}


/**
 * Constructor.
 *
 * @param enableDebug True to enable debugging
 */
JavaProcess::JavaProcess(bool enableDebug) : debug(enableDebug)
{
	// Intentionally empty
}


/**
 * Destructor.
 */
JavaProcess::~JavaProcess()
{
	try
	{
		this->Stop(TIMEOUT_EXIT);
	}
	catch (...)
	{
		// A destructor must not throw
	}
}


/**
 * Start the process. Does not wait for it, all messages are sent as soon as it is ready.
 */
void JavaProcess::Init()
{
	this->Start();
}


/**
 * Start the process and the threads to communicate with it.
 *
 * @return True on success
 */
bool JavaProcess::Start()
{
	const PathString folder = GetExtensionFolder();
	if (folder.empty())
	{
		ReaDebug() << "Could not retrieve library path.";
		return false;
	}
	const PathString javaHome = folder + ToPath("java-runtime");
	this->javaHomePath = ToUTF8(javaHome);
	this->logFile = std::string(GetResourcePath()) + "/DrivenByMoss4Reaper-Java.log";

	std::vector<PathString> arguments;
	if (this->debug)
		arguments.push_back(ToPath("-agentlib:jdwp=transport=dt_socket,address=8989,server=y,suspend=y"));
	// Necessary to load the USB, HID and gamepad libraries without warnings
	arguments.push_back(ToPath("--enable-native-access=ALL-UNNAMED"));
	// The process is started in the folder of the extension. Relative paths prevent all issues with special characters
	arguments.push_back(ToPath("-cp"));
	arguments.push_back(ToPath("drivenbymoss-libs/*"));
#ifdef __APPLE__
	// No icon in the dock and no own menu
	arguments.push_back("-Dapple.awt.UIElement=true");
#endif
	arguments.push_back(ToPath("de.mossgrabers.reaper.process.ProcessMain"));
#ifdef __APPLE__
	// MacOS would slow down the process if no window is open
	arguments.push_back("-NSAppSleepDisabled");
	arguments.push_back("YES");
#endif

	ReaDebug::Log("DrivenByMoss: Starting Java process.\n");
	const std::string error = this->process.Start(javaHome + JAVA_EXECUTABLE, arguments, folder, ToPath(this->logFile));
	if (!error.empty())
	{
		ReaDebug() << "Could not start the Java process. " << error;
		return false;
	}

	this->isConnectionLost = false;
	this->isConnected = false;
	this->isInfrastructureStarted = false;
	this->isResponding = true;
	this->isStopping = false;
	this->sendQueue.clear();
	this->sendQueueSize = 0;
	this->isRunning = true;

	this->sender = std::thread([this]() { this->SendMessages(); });
	this->receiver = std::thread([this]() { this->ReceiveMessages(); });

	MessageWriter hello{ MessageType::Hello };
	hello.WriteInt(ProcessProtocol::PROTOCOL_VERSION);
	this->Send(hello);
	if (ENABLE_JAVA_START)
	{
		MessageWriter startup{ MessageType::Startup };
		startup.WriteString(GetResourcePath()).WriteString(GetAppVersion());
		this->Send(startup);
	}
	return true;
}


/**
 * Stop the process and all threads.
 *
 * @param timeout The time to wait for the process to end itself in milliseconds
 */
void JavaProcess::Stop(int timeout)
{
	if (!this->isRunning)
		return;
	this->isRunning = false;

	{
		const std::lock_guard<std::mutex> lock(this->sendMutex);
		this->isStopping = true;
	}
	this->sendCondition.notify_all();

	// The sender closes the connection after all messages are sent, which ends the process. If it already confirmed that
	// everything is stopped and stored, there is no need to wait
	if (this->isShutdown || !this->process.WaitForExit(timeout))
	{
		if (!this->isShutdown)
			ReaDebug::Log("DrivenByMoss: Java process did not end, killing it.\n");
		this->process.Kill();
		this->process.WaitForExit(TIMEOUT_EXIT);
	}
	if (this->sender.joinable())
		this->sender.join();
	if (this->receiver.joinable())
		this->receiver.join();
	this->process.Release();
	ReaDebug::Log("DrivenByMoss: Java process stopped.\n");
}


/** {@inheritDoc} */
bool JavaProcess::CheckConnection()
{
	if (!this->isRunning || !this->isConnectionLost)
		return false;

	const bool isRestart = this->isConnected && !this->wasRestarted;
	this->Stop(TIMEOUT_EXIT);

	ReaDebug() << "The Java process ended unexpectedly (exit code " << this->process.GetExitCode() << "). See " << this->logFile << (isRestart ? ". Restarting it." : ". Please restart Reaper.");
	if (!isRestart)
		return false;

	this->wasRestarted = true;
	if (!this->Start())
		return false;
	if (!this->documentSettings.empty())
	{
		MessageWriter message{ MessageType::SetFormattedDocumentSettings };
		message.WriteString(this->documentSettings);
		this->Send(message);
	}
	return true;
}


/** {@inheritDoc} */
void JavaProcess::StartInfrastructure()
{
	// Send all available FX
	const char* name{ nullptr };
	const char* ident{ nullptr };
	int count = 0;
	while (EnumInstalledFX(count, &name, &ident))
	{
		MessageWriter message{ MessageType::AddDevice };
		message.WriteString(name == nullptr ? "" : name).WriteString(ident == nullptr ? "" : ident);
		this->Send(message);
		count++;
	}

	this->Send(MessageType::StartInfrastructure);
}


/** {@inheritDoc} */
void JavaProcess::ShutdownControllers()
{
	ReaDebug::Log("DrivenByMoss: Shutting down controllers.\n");

	// Wait, so that the controllers can clear their displays and LEDs
	if (!this->isRunning)
		return;
	Buffer result;
	this->isShutdown = this->Request(MessageType::Shutdown, TIMEOUT_SHUTDOWN, result);
	if (!this->isShutdown)
		ReaDebug::Log("DrivenByMoss: Controllers were not shut down in time.\n");
}


/** {@inheritDoc} */
void JavaProcess::RestartControllers()
{
	this->Send(MessageType::RestartControllers);
}


/** {@inheritDoc} */
void JavaProcess::DisplayWindow()
{
	this->process.AllowForeground();
	this->Send(MessageType::DisplayWindow);
}


/** {@inheritDoc} */
void JavaProcess::DisplayProjectWindow()
{
	this->process.AllowForeground();
	this->Send(MessageType::DisplayProjectWindow);
}


/** {@inheritDoc} */
void JavaProcess::DisplayParameterWindow()
{
	this->process.AllowForeground();
	this->Send(MessageType::DisplayParameterWindow);
}


/** {@inheritDoc} */
void JavaProcess::UpdateModel(const std::string& data)
{
	MessageWriter message{ MessageType::UpdateModel };
	message.WriteString(data);
	this->Send(message);
}


/**
 * Sends a MIDI message, which was received from a device, to the Java process.
 *
 * @param deviceID The ID of the MIDI input
 * @param data     The MIDI message
 * @param size     The number of bytes of the message
 */
void JavaProcess::OnMIDIEvent(int deviceID, const unsigned char* data, int size)
{
	MessageWriter message{ MessageType::MidiEvent };
	message.WriteInt(deviceID).WriteBytes(data, size);
	this->Send(message);
}


/** {@inheritDoc} */
void JavaProcess::SetDefaultDocumentSettings()
{
	this->documentSettings.clear();
	this->Send(MessageType::SetDefaultDocumentSettings);
}


/** {@inheritDoc} */
std::string JavaProcess::GetFormattedDocumentSettings()
{
	// There is nothing to ask for if the controllers are not started yet
	if (!this->isRunning || this->isConnectionLost || !this->isInfrastructureStarted || !this->isResponding)
		return this->documentSettings;

	Buffer result;
	if (this->Request(MessageType::GetFormattedDocumentSettings, TIMEOUT_DOCUMENT_SETTINGS, result))
	{
		const std::string settings = MessageReader(result).ReadString();
		// Is empty if there are no controllers
		if (!settings.empty())
			this->documentSettings = settings;
	}
	else
		ReaDebug::Log("DrivenByMoss: No answer from the Java process, using the last known project settings.\n");
	return this->documentSettings;
}


/** {@inheritDoc} */
void JavaProcess::SetFormattedDocumentSettings(const std::string& data)
{
	// The string might contain additional data after the terminating null character
	const std::string line{ data.c_str() };
	this->documentSettings += line;
	this->documentSettings += '\n';

	MessageWriter message{ MessageType::SetFormattedDocumentSettings };
	message.WriteString(line);
	this->Send(message);
}


/**
 * Add a message to the queue for sending. Does not block. Can be called from all threads.
 *
 * @param message The message to send
 */
void JavaProcess::Send(MessageWriter& message)
{
	Buffer buffer = message.Finish();
	{
		const std::lock_guard<std::mutex> lock(this->sendMutex);
		if (this->isStopping || this->isConnectionLost)
			return;
		this->sendQueueSize += buffer.size();
		this->sendQueue.push_back(std::move(buffer));
		if (this->sendQueueSize > MAX_SEND_QUEUE_SIZE)
		{
			ReaDebug::Log("DrivenByMoss: Java process does not respond anymore.\n");
			this->isConnectionLost = true;
		}
	}
	this->sendCondition.notify_one();
}


/**
 * Send a message without data.
 *
 * @param type The type of the message
 */
void JavaProcess::Send(MessageType type)
{
	MessageWriter message{ type };
	this->Send(message);
}


/**
 * Send a message and wait for the answer. Only to be called from the main thread.
 *
 * @param type    The type of the message
 * @param timeout The maximum time to wait in milliseconds
 * @param result  The data of the answer
 * @return False if there was no answer in time
 */
bool JavaProcess::Request(MessageType type, int timeout, Buffer& result)
{
	std::int32_t request;
	{
		const std::lock_guard<std::mutex> lock(this->responseMutex);
		request = ++this->requestCounter;
		this->openRequest = request;
		this->hasResponse = false;
	}

	MessageWriter message{ type, request };
	this->Send(message);

	std::unique_lock<std::mutex> lock(this->responseMutex);
	this->responseCondition.wait_for(lock, std::chrono::milliseconds(timeout), [this]() noexcept { return this->hasResponse || this->isConnectionLost; });
	this->openRequest = 0;
	this->isResponding = this->hasResponse;
	if (!this->hasResponse)
		return false;
	result = std::move(this->response);
	return true;
}


/**
 * Executed in the sender thread. Sends all messages from the queue as well as all received MIDI messages. These are not
 * forwarded by the main thread to keep the latency low: the reactions to them are already available when the main thread
 * executes its next update.
 */
void JavaProcess::SendMessages()
{
	const auto midiHandler = [this](int deviceID, const unsigned char* data, int size) { this->OnMIDIEvent(deviceID, data, size); };

	std::unique_lock<std::mutex> lock(this->sendMutex);
	while (true)
	{
		this->sendCondition.wait_for(lock, MIDI_INTERVAL, [this]() noexcept { return this->isStopping || !this->sendQueue.empty(); });
		if (!this->isStopping)
		{
			lock.unlock();
			if (this->isInfrastructureStarted)
				BackendFunctions::FetchIncomingMidi(midiHandler);
			lock.lock();
		}
		if (this->sendQueue.empty())
		{
			if (this->isStopping)
				break;
			continue;
		}

		const Buffer buffer = std::move(this->sendQueue.front());
		this->sendQueue.pop_front();
		this->sendQueueSize -= buffer.size();

		lock.unlock();
		const bool isSent = this->process.Write(buffer.data(), buffer.size());
		lock.lock();
		if (!isSent)
		{
			this->sendQueue.clear();
			this->sendQueueSize = 0;
		}
	}
	lock.unlock();
	this->process.CloseWrite();
}


/**
 * Executed in the receiver thread. Receives and executes all messages from the process.
 */
void JavaProcess::ReceiveMessages()
{
	try
	{
		std::array<std::uint8_t, ProcessProtocol::HEADER_SIZE> header{};
		while (this->process.Read(header.data(), header.size()))
		{
			const std::uint32_t length = MessageReader::ToUInt32(header);
			if (length < ProcessProtocol::HEADER_SIZE - 4 || length > ProcessProtocol::MAX_MESSAGE_LENGTH)
			{
				ReaDebug::Log("DrivenByMoss: Received broken data from the Java process.\n");
				break;
			}

			Buffer data(length - (ProcessProtocol::HEADER_SIZE - 4));
			if (!data.empty() && !this->process.Read(data.data(), data.size()))
				break;

			const MessageType type = static_cast<MessageType>(std::get<4>(header));
			const std::int32_t request = gsl::narrow_cast<std::int32_t>(MessageReader::ToUInt32(gsl::span<const std::uint8_t>(header).subspan(5, 4)));
			try
			{
				this->HandleMessage(type, request, data);
			}
			catch (const std::exception& ex)
			{
				ReaDebug::Log(std::string("DrivenByMoss: Could not execute message from the Java process: ") + ex.what() + "\n");
			}
		}
	}
	catch (const std::exception& ex)
	{
		ReaDebug::Log(std::string("DrivenByMoss: Connection to the Java process is broken: ") + ex.what() + "\n");
	}

	{
		// Prevents that the notification gets lost
		const std::lock_guard<std::mutex> lock(this->responseMutex);
		this->isConnectionLost = true;
	}
	this->responseCondition.notify_all();
}


/**
 * Execute a message from the process. Must never wait for the main thread.
 *
 * @param type    The type of the message
 * @param request The number of the request or 0 if no answer is expected
 * @param data    The data of the message
 */
void JavaProcess::HandleMessage(MessageType type, std::int32_t request, Buffer& data)
{
	MessageReader reader{ data };

	switch (type)
	{
	case MessageType::Hello:
	{
		const int version = reader.ReadInt();
		const std::string javaVersion = reader.ReadString();
		ReaDebug::Log("DrivenByMoss: Java process is connected, Java version: " + javaVersion + "\n");
		if (version == ProcessProtocol::PROTOCOL_VERSION)
			this->isConnected = true;
		else
			ReaDebug() << "The versions of the extension and the files in the folder drivenbymoss-libs do not match.";
		break;
	}

	case MessageType::InfrastructureStarted:
		this->isInfrastructureStarted = true;
		break;

	case MessageType::Response:
	{
		this->isResponding = true;
		{
			const std::lock_guard<std::mutex> lock(this->responseMutex);
			// Ignore answers which are too late
			if (request == 0 || request != this->openRequest)
				return;
			this->response = std::move(data);
			this->hasResponse = true;
		}
		this->responseCondition.notify_all();
		break;
	}

	case MessageType::ProcessNoArg:
	{
		const std::string processor = reader.ReadString();
		const std::string command = reader.ReadString();
		BackendFunctions::ProcessNoArg(processor, command);
		break;
	}

	case MessageType::ProcessStringArg:
	{
		const std::string processor = reader.ReadString();
		const std::string command = reader.ReadString();
		const std::string value = reader.ReadString();
		BackendFunctions::ProcessStringArg(processor, command, value);
		break;
	}

	case MessageType::ProcessStringArgs:
	{
		const std::string processor = reader.ReadString();
		const std::string command = reader.ReadString();
		std::vector<std::string> values;
		for (int count = reader.ReadInt(); count > 0; count--)
			values.push_back(reader.ReadString());
		BackendFunctions::ProcessStringArgs(processor, command, values);
		break;
	}

	case MessageType::ProcessIntArg:
	{
		const std::string processor = reader.ReadString();
		const std::string command = reader.ReadString();
		const int value = reader.ReadInt();
		BackendFunctions::ProcessIntArg(processor, command, value);
		break;
	}

	case MessageType::ProcessDoubleArg:
	{
		const std::string processor = reader.ReadString();
		const std::string command = reader.ReadString();
		const double value = reader.ReadDouble();
		BackendFunctions::ProcessDoubleArg(processor, command, value);
		break;
	}

	case MessageType::EnableUpdates:
	{
		const std::string processor = reader.ReadString();
		const bool enable = reader.ReadByte() != 0;
		BackendFunctions::EnableUpdates(processor, enable);
		break;
	}

	case MessageType::DelayUpdates:
		BackendFunctions::DelayUpdates(reader.ReadString());
		break;

	case MessageType::ProcessMidiArg:
	{
		const int deviceID = reader.ReadInt();
		const int status = reader.ReadInt();
		const int data1 = reader.ReadInt();
		const int data2 = reader.ReadInt();
		BackendFunctions::ProcessMidiArg(deviceID, status, data1, data2);
		break;
	}

	case MessageType::GetMidiInputs:
		this->SendDevices(request, BackendFunctions::GetMidiInputs());
		break;

	case MessageType::GetMidiOutputs:
		this->SendDevices(request, BackendFunctions::GetMidiOutputs());
		break;

	case MessageType::OpenMidiInput:
		this->SendResult(request, BackendFunctions::OpenMidiInput(reader.ReadInt()));
		break;

	case MessageType::OpenMidiOutput:
		this->SendResult(request, BackendFunctions::OpenMidiOutput(reader.ReadInt()));
		break;

	case MessageType::CloseMidiInput:
		BackendFunctions::CloseMidiInput(reader.ReadInt());
		break;

	case MessageType::CloseMidiOutput:
		BackendFunctions::CloseMidiOutput(reader.ReadInt());
		break;

	case MessageType::SendMidiData:
	{
		const int deviceID = reader.ReadInt();
		BackendFunctions::SendMidiData(deviceID, reader.ReadBytes());
		break;
	}

	case MessageType::SetNoteInputFilters:
	{
		const int deviceID = reader.ReadInt();
		const int noteInputIndex = reader.ReadInt();
		std::vector<std::string> filters;
		for (int count = reader.ReadInt(); count > 0; count--)
			filters.push_back(reader.ReadString());
		BackendFunctions::SetNoteInputFilters(deviceID, noteInputIndex, filters);
		break;
	}

	case MessageType::SetNoteInputKeyTable:
	case MessageType::SetNoteInputVelocityTable:
	{
		const int deviceID = reader.ReadInt();
		const int noteInputIndex = reader.ReadInt();
		std::array<int, 128> table{};
		if (reader.ReadInt() != gsl::narrow_cast<int>(table.size()))
			return;
		for (int& value : table)
			value = reader.ReadInt();
		if (type == MessageType::SetNoteInputKeyTable)
			BackendFunctions::SetNoteInputKeyTranslationTable(deviceID, noteInputIndex, table);
		else
			BackendFunctions::SetNoteInputVelocityTranslationTable(deviceID, noteInputIndex, table);
		break;
	}

	default:
		ReaDebug::Log("DrivenByMoss: Unknown message from the Java process: " + std::to_string(static_cast<int>(type)) + "\n");
		break;
	}
}


/**
 * Answer a request with a list of MIDI devices.
 *
 * @param request The number of the request
 * @param devices The IDs and names of the devices
 */
void JavaProcess::SendDevices(std::int32_t request, const std::map<int, std::string>& devices)
{
	MessageWriter message{ MessageType::Response, request };
	message.WriteInt(gsl::narrow_cast<std::int32_t>(devices.size()));
	for (const auto& device : devices)
		message.WriteInt(device.first).WriteString(device.second);
	this->Send(message);
}


/**
 * Answer a request with a boolean.
 *
 * @param request The number of the request
 * @param result  The result to send
 */
void JavaProcess::SendResult(std::int32_t request, bool result)
{
	MessageWriter message{ MessageType::Response, request };
	message.WriteByte(result ? 1 : 0);
	this->Send(message);
}
