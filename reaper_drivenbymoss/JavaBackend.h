// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_JAVABACKEND_H_
#define _DBM_JAVABACKEND_H_

#include <string>

#include "CodeAnalysis.h"


/**
 * Interface to the Java side of the extension. All methods must only be called from the main thread.
 */
class JavaBackend
{
public:
	JavaBackend() = default;
	JavaBackend(const JavaBackend&) = delete;
	JavaBackend& operator=(const JavaBackend&) = delete;
	JavaBackend(JavaBackend&&) = delete;
	JavaBackend& operator=(JavaBackend&&) = delete;
	virtual ~JavaBackend() = default;

	virtual bool IsRunning() const noexcept = 0;
	virtual const std::string& GetJavaHomePath() const noexcept = 0;

	/**
	 * Called regularly to check if the Java side is still alive.
	 *
	 * @return True if the Java side was restarted, StartInfrastructure needs to be called again
	 */
	// Overrides can throw
	DISABLE_WARNING_PUSH
	DISABLE_WARNING_CAN_BE_NOEXCEPT
	virtual bool CheckConnection()
	{
		return false;
	}
	DISABLE_WARNING_POP

	/**
	 * Check who forwards the received MIDI messages to the Java side.
	 *
	 * @return True if the backend fetches them itself otherwise OnMIDIEvent must be called
	 */
	virtual bool IsFetchingMIDI() const noexcept
	{
		return false;
	}

	virtual void StartInfrastructure() = 0;
	virtual void ShutdownControllers() = 0;
	virtual void RestartControllers() = 0;

	virtual void DisplayWindow() = 0;
	virtual void DisplayProjectWindow() = 0;
	virtual void DisplayParameterWindow() = 0;

	virtual void UpdateModel(const std::string& data) = 0;
	virtual void OnMIDIEvent(int deviceID, const unsigned char* message, int size) = 0;

	virtual void SetDefaultDocumentSettings() = 0;
	virtual std::string GetFormattedDocumentSettings() = 0;
	virtual void SetFormattedDocumentSettings(const std::string& data) = 0;
};

#endif /* _DBM_JAVABACKEND_H_ */
