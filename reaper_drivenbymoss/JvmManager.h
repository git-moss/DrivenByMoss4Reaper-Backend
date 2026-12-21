// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_JVMMANAGER_H_
#define _DBM_JVMMANAGER_H_

#include <string>
#include <memory>
#include <vector>

#ifndef _WIN32
#include <atomic>
#include <thread>
#include <signal.h>
#endif

#include "CodeAnalysis.h"
#include "JavaBackend.h"
#include "WrapperJNI.h"


/**
 * Manages the start and stop of a Java Virtual Machine which runs inside of the Reaper process.
 */
class JvmManager : public JavaBackend
{
public:
	JvmManager(bool enableDebug);
	JvmManager(const JvmManager&) = delete;
	JvmManager& operator=(const JvmManager&) = delete;
	JvmManager(JvmManager&&) = delete;
	JvmManager& operator=(JvmManager&&) = delete;
	~JvmManager() override;

	void Init(void* functions[]);
	void ShutdownControllers() override;

	bool IsRunning() const noexcept override
	{
		return this->isInitialised && this->isJavaAvailable && this->jvm != nullptr;
	}

	const std::string& GetJavaHomePath() const noexcept override
	{
		return this->javaHomePath;
	}

	void DisplayWindow() override;
	void DisplayProjectWindow() override;
	void DisplayParameterWindow() override;
	void RestartControllers() override;
	void UpdateModel(const std::string& data) override;

	void StartInfrastructure() override;

	void SetDefaultDocumentSettings() override;
	std::string GetFormattedDocumentSettings() override;
	void SetFormattedDocumentSettings(const std::string& data) override;

	jobject CreateTreeMap(JNIEnv& env);
	void AddToTreeMap(JNIEnv& env, jobject treeMap, jint key, const std::string& value);

	void OnMIDIEvent(int deviceID, const unsigned char* message, int size) override;

private:
	std::string javaHomePath;
	std::string jvmCmdOptions;
	std::string classpath;

	// Pointer to the JVM (Java Virtual Machine)
	JavaVM* jvm;

	// JVM invocation options
	std::unique_ptr<JavaVMOption[]> options;

#ifdef _WIN32
	HMODULE jvmLibHandle;
#else
	void* jvmLibHandle;

	// The signal handlers installed by the JVM. They must stay active as long as the JVM is running
	struct sigaction jvmSigBusAction {};
	struct sigaction jvmSigSegvAction {};

	std::thread signalWatchdog;
	std::atomic<bool> isSignalWatchdogRunning{ false };
	int numSignalHandlerLogs{ 0 };
#endif

	bool debug;
	bool isInitialised{ false };
	// True if all required Java classes and methods were found
	bool isJavaAvailable{ false };
	bool isCleanShutdown{ false };

	jclass treeMapClass{ nullptr };
	jmethodID treeMapConstructor{ nullptr };
	jmethodID treeMapPutMethod{ nullptr };
	jclass integerClass{ nullptr };
	jmethodID integerConstructor{ nullptr };

	jclass controllerClass{ nullptr };
	jmethodID methodIDShutdown{ nullptr };
	jmethodID methodIDStartup{ nullptr };
	jmethodID methodIDAddDevice{ nullptr };
	jmethodID methodIDStartInfrastructure{ nullptr };
	jmethodID methodIDDisplayWindow{ nullptr };
	jmethodID methodIDDisplayProjectWindow{ nullptr };
	jmethodID methodIDDisplayParameterWindow{ nullptr };
	jmethodID methodIDResetController{ nullptr };
	jmethodID methodIDUpdateModel{ nullptr };
	jmethodID methodIDSetDefaultDocumentSettings{ nullptr };
	jmethodID methodIDGetFormattedDocumentSettings{ nullptr };
	jmethodID methodIDSetFormattedDocumentSettings{ nullptr };
	jmethodID methodIDOnMIDIEvent{ nullptr };

	void Create();
	DISABLE_WARNING_ARRAY_POINTER_DECAY
	bool RegisterMethods(JNIEnv& env, void* functions[]);
	void StartApp(JNIEnv& env);

	bool LoadJvmLibrary();
	std::string LookupJvmLibrary(const std::string& theJavaHomePath) const;
	std::string CreateClasspath(const std::string& libDir) const;
	std::vector<std::string> GetDirectoryFiles(const std::string& dir) const;
	std::string GetLibraryPath() const;

	void HandleException(JNIEnv& env, const char* message) const;
	bool HasEnding(std::string const& fullString, std::string const& ending) const;

#ifndef _WIN32
	void StartSignalWatchdog();
	void StopSignalWatchdog() noexcept;
	void RestoreSignalHandler(int signalNumber, const struct sigaction& jvmAction) noexcept;
#endif

	JNIEnv* GetEnv();
	jclass FindGlobalClass(JNIEnv& env, const char* name) const;
	bool RetrieveMethods(JNIEnv& env);
	jmethodID RetrieveMethod(JNIEnv& env, const char* name, const char* signature);
};

#endif /* _DBM_JVMMANAGER_H_ */
