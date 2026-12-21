// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#include "stdafx.h"

#define REAPERAPI_IMPLEMENT

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <numeric>
#include <set>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <wdltypes.h>
#include <lineparse.h>

#include "resource.h"

#include "BackendFunctions.h"
#include "CodeAnalysis.h"
#include "DrivenByMossSurface.h"
#include "JavaProcess.h"
#include "JvmManager.h"
#include "LocalMidiEventDispatcher.h"
#include "MidiProcessingStructures.h"
#include "ReaDebug.h"
#include "StringUtils.h"

// The minimum required version of Reaper
constexpr int REQUIRED_MAJOR_VERSION{ 7 };
constexpr int REQUIRED_MINOR_VERSION{ 55 };

midi_Input* (*GetMidiInput)(int idx);
midi_Output* (*GetMidiOutput)(int idx);

// The global extension variables required to bridge from C to C++,
// static keyword restricts the visibility of a function to the file
REAPER_PLUGIN_HINSTANCE pluginInstanceHandle = nullptr;
gaccel_register_t openDBMConfigureWindowAccel = { {0,0,0}, "DrivenByMoss: Open the configuration window." };
gaccel_register_t openDBMProjectWindowAccel = { {0,0,0}, "DrivenByMoss: Open the project settings window." };
gaccel_register_t openDBMParameterWindowAccel = { {0,0,0}, "DrivenByMoss: Open the parameter settings window." };
gaccel_register_t restartControllersAccel = { {0,0,0}, "DrivenByMoss: Restart all controllers." };

// Access to the Java side, either in its own process or via JNI
std::unique_ptr<JavaBackend> jvmManager;

// The audio hook for MIDI communication
audio_hook_register_t audioHook;

// The active MIDI inputs and their note input data, read from the audio thread
MidiInputRegistry midiInputRegistry;

// Java to internal Reaper
LocalMidiEventDispatcher localMidiEventDispatcher{};


void BackendFunctions::ProcessNoArg(const std::string& processor, const std::string& command)
{
	const SurfaceAccess surface;
	if (surface.IsAvailable())
		surface->GetOscParser().Process(processor, command);
}


void BackendFunctions::ProcessStringArg(const std::string& processor, const std::string& command, const std::string& value)
{
	const SurfaceAccess surface;
	if (surface.IsAvailable())
		surface->GetOscParser().Process(processor, command, value);
}


void BackendFunctions::ProcessStringArgs(const std::string& processor, const std::string& command, std::vector<std::string>& values)
{
	const SurfaceAccess surface;
	if (surface.IsAvailable())
		surface->GetOscParser().Process(processor, command, values);
}


void BackendFunctions::ProcessIntArg(const std::string& processor, const std::string& command, int value)
{
	const SurfaceAccess surface;
	if (surface.IsAvailable())
		surface->GetOscParser().Process(processor, command, value);
}


void BackendFunctions::ProcessDoubleArg(const std::string& processor, const std::string& command, double value)
{
	const SurfaceAccess surface;
	if (surface.IsAvailable())
		surface->GetOscParser().Process(processor, command, value);
}


void BackendFunctions::EnableUpdates(const std::string& processor, bool enable)
{
	const SurfaceAccess surface;
	if (!surface.IsAvailable())
		return;
	std::string name{ processor };
	surface->GetDataCollector().EnableUpdate(name, enable);
}


void BackendFunctions::DelayUpdates(const std::string& processor)
{
	const SurfaceAccess surface;
	if (!surface.IsAvailable())
		return;
	std::string name{ processor };
	surface->GetDataCollector().DelayUpdate(name);
}


void BackendFunctions::ProcessMidiArg(int deviceID, int status, int data1, int data2)
{
	const SurfaceAccess surface;
	if (!surface.IsAvailable())
		return;

	localMidiEventDispatcher.Push(deviceID, gsl::narrow_cast<unsigned char>(status), gsl::narrow_cast<unsigned char>(data1), gsl::narrow_cast<unsigned char>(data2));
}


std::map<int, std::string> BackendFunctions::GetMidiInputs()
{
	std::map<int, std::string> devices;
	const int numMidiInputs = GetNumMIDIInputs();
	for (int deviceID = 0; deviceID < numMidiInputs; deviceID++)
	{
		// Only add MIDI inputs which are open
		const midi_Input* midiin = GetMidiInput(deviceID);
		if (!midiin)
			continue;

		char buf[512];
		DISABLE_WARNING_ARRAY_POINTER_DECAY
		if (GetMIDIInputNameNoAlias(deviceID, buf, sizeof(buf)))
			devices[deviceID] = buf;
	}
	return devices;
}


std::map<int, std::string> BackendFunctions::GetMidiOutputs()
{
	std::map<int, std::string> devices;
	const int numMidiOutputs = GetNumMIDIOutputs();
	for (int deviceID = 0; deviceID < numMidiOutputs; deviceID++)
	{
		// Only add MIDI outputs which are open
		const midi_Output* midiout = GetMidiOutput(deviceID);
		if (!midiout)
			continue;

		char buf[512];
		DISABLE_WARNING_ARRAY_POINTER_DECAY
		if (GetMIDIOutputNameNoAlias(deviceID, buf, sizeof(buf)))
			devices[deviceID] = buf;
	}
	return devices;
}


bool BackendFunctions::OpenMidiInput(int deviceID)
{
	if (deviceID < 0 || deviceID >= GetNumMIDIInputs())
		return false;
	midiInputRegistry.SetInputActive(deviceID, true);
	return true;
}


bool BackendFunctions::OpenMidiOutput(int deviceID) noexcept
{
	// Reaper has already opened the output, only check if it exists
	return deviceID >= 0 && deviceID < GetNumMIDIOutputs();
}


void BackendFunctions::CloseMidiInput(int deviceID)
{
	// The note inputs are created again when the input is opened
	midiInputRegistry.RemoveInput(deviceID);
}


void BackendFunctions::CloseMidiOutput(int deviceID) noexcept
{
	// Not used, the output is managed by Reaper
}


void BackendFunctions::SendMidiData(int deviceID, std::vector<std::uint8_t> data)
{
	const SurfaceAccess surface;
	if (!surface.IsAvailable() || data.empty())
		return;
	if (data.size() > kSyx64k_Max)
	{
		ReaDebug::Log("DrivenByMoss: Attempt to send MIDI message greater 64k.\n");
		return;
	}

	MidiOutMessage message{};
	message.deviceId = gsl::narrow_cast<uint32_t>(deviceID);
	message.data = std::move(data);
	surface->EnqueueOutgoingMidi(std::move(message));
}


void BackendFunctions::FetchIncomingMidi(const std::function<void(int, const unsigned char*, int)>& handler)
{
	const SurfaceAccess surface;
	if (surface.IsAvailable())
		surface->FetchIncomingMidi(handler);
}


/**
 * Convert hex string to vector of unsigned char.
 *
 * @param hexStr The hex codes to parse, needs to be an equal number of characters
 * @return The parsed pair-characters as byte numbers
 */
static std::vector<unsigned char> ParseHexFilter(const std::string& hexStr)
{
	std::vector<unsigned char> result;
	for (size_t i = 0; i < hexStr.length(); i += 2)
	{
		std::string byteStr = hexStr.substr(i, 2);
		unsigned int byteVal;
		std::stringstream ss;
		ss << std::hex << byteStr;
		ss >> byteVal;
		result.push_back(static_cast<unsigned char>(byteVal));
	}
	return result;
}


static constexpr bool IsValidNoteInput(int noteInputIndex) noexcept
{
	return noteInputIndex >= 0 && noteInputIndex < gsl::narrow_cast<int>(MAX_NOTE_INPUTS);
}


void BackendFunctions::SetNoteInputFilters(int deviceID, int noteInputIndex, const std::vector<std::string>& filters)
{
	if (!IsValidNoteInput(noteInputIndex))
		return;

	FilterSet parsed;
	for (std::string hex : filters)
	{
		// This parser expects 2, 4 or 6 characters (status, data1, data2)!
		hex.erase(std::remove_if(hex.begin(), hex.end(), ::isspace), hex.end());
		if (hex.length() == 2 || hex.length() == 4 || hex.length() == 6)
			parsed.push_back(ParseHexFilter(hex));
	}

	midiInputRegistry.SetFilters(deviceID, static_cast<size_t>(noteInputIndex), std::move(parsed));
}


void BackendFunctions::SetNoteInputKeyTranslationTable(int deviceID, int noteInputIndex, const std::array<int, 128>& table)
{
	if (!IsValidNoteInput(noteInputIndex))
		return;
	midiInputRegistry.SetKeyTable(deviceID, static_cast<size_t>(noteInputIndex), table);
}


void BackendFunctions::SetNoteInputVelocityTranslationTable(int deviceID, int noteInputIndex, const std::array<int, 128>& table)
{
	if (!IsValidNoteInput(noteInputIndex))
		return;
	midiInputRegistry.SetVelocityTable(deviceID, static_cast<size_t>(noteInputIndex), table);
}


// The JNI callbacks which are only used if Java runs inside of the Reaper process. They only convert the parameters


/**
 * Convert a Java string.
 *
 * @param env    The JNI environment
 * @param text   The Java string, might be null
 * @param result Where to store the converted string
 * @return False if the string is null or could not be converted
 */
static bool ToString(JNIEnv* env, jstring text, std::string& result)
{
	if (env == nullptr || text == nullptr)
		return false;
	const char* chars = env->GetStringUTFChars(text, nullptr);
	if (chars == nullptr)
		return false;
	result = chars;
	env->ReleaseStringUTFChars(text, chars);
	return true;
}


static std::vector<std::string> ToStrings(JNIEnv* env, jobjectArray values)
{
	std::vector<std::string> result;
	if (env == nullptr)
		return result;
	const jsize count = env->GetArrayLength(values);
	for (jsize i = 0; i < count; i++)
	{
		// jobject is not polymorphic
		DISABLE_WARNING_NO_STATIC_DOWNCAST
		jstring value = static_cast<jstring>(env->GetObjectArrayElement(values, i));
		std::string text;
		if (ToString(env, value, text))
			result.push_back(text);
		env->DeleteLocalRef(value);
	}
	return result;
}


static void ProcessNoArgCPP(JNIEnv* env, jobject object, jstring processor, jstring command)
{
	std::string proc;
	std::string cmd;
	if (!ToString(env, processor, proc))
		return;
	ToString(env, command, cmd);
	BackendFunctions::ProcessNoArg(proc, cmd);
}


static void ProcessStringArgCPP(JNIEnv* env, jobject object, jstring processor, jstring command, jstring value)
{
	std::string proc;
	std::string cmd;
	std::string val;
	if (!ToString(env, processor, proc) || !ToString(env, value, val))
		return;
	ToString(env, command, cmd);
	BackendFunctions::ProcessStringArg(proc, cmd, val);
}


static void ProcessStringArgsCPP(JNIEnv* env, jobject object, jstring processor, jstring command, jobjectArray values)
{
	std::string proc;
	std::string cmd;
	if (!ToString(env, processor, proc))
		return;
	ToString(env, command, cmd);
	std::vector<std::string> parameters = ToStrings(env, values);
	BackendFunctions::ProcessStringArgs(proc, cmd, parameters);
}


static void ProcessIntArgCPP(JNIEnv* env, jobject object, jstring processor, jstring command, jint value)
{
	std::string proc;
	std::string cmd;
	if (!ToString(env, processor, proc))
		return;
	ToString(env, command, cmd);
	BackendFunctions::ProcessIntArg(proc, cmd, gsl::narrow_cast<int>(value));
}


static void ProcessDoubleArgCPP(JNIEnv* env, jobject object, jstring processor, jstring command, jdouble value)
{
	std::string proc;
	std::string cmd;
	if (!ToString(env, processor, proc))
		return;
	ToString(env, command, cmd);
	BackendFunctions::ProcessDoubleArg(proc, cmd, value);
}


static void EnableUpdatesCPP(JNIEnv* env, jobject object, jstring processor, jboolean enable)
{
	std::string proc;
	if (ToString(env, processor, proc))
		BackendFunctions::EnableUpdates(proc, enable);
}


static void DelayUpdatesCPP(JNIEnv* env, jobject object, jstring processor)
{
	std::string proc;
	if (ToString(env, processor, proc))
		BackendFunctions::DelayUpdates(proc);
}


static void ProcessMidiArgCPP(const JNIEnv* env, jobject object, jint deviceID, jint status, jint data1, jint data2)
{
	BackendFunctions::ProcessMidiArg(deviceID, status, data1, data2);
}


static jobject ToTreeMap(JNIEnv* env, const std::map<int, std::string>& devices)
{
	// Prevents that the JVM manager is deleted
	const SurfaceAccess surface;
	if (env == nullptr || !surface.IsAvailable())
		return nullptr;
	// The JNI callbacks are only used with this implementation
	DISABLE_WARNING_NO_STATIC_DOWNCAST
	JvmManager& manager = static_cast<JvmManager&>(*surface->jvmManager);
	jobject treeMap = manager.CreateTreeMap(*env);
	for (const auto& device : devices)
		manager.AddToTreeMap(*env, treeMap, device.first, device.second);
	return treeMap;
}


static jobject GetMidiInputsCPP(JNIEnv* env, jobject object)
{
	return ToTreeMap(env, BackendFunctions::GetMidiInputs());
}


static jobject GetMidiOutputsCPP(JNIEnv* env, jobject object)
{
	return ToTreeMap(env, BackendFunctions::GetMidiOutputs());
}


static jboolean OpenMidiInputCPP(JNIEnv* env, jobject object, jint deviceID)
{
	return BackendFunctions::OpenMidiInput(gsl::narrow_cast<int>(deviceID)) ? JNI_TRUE : JNI_FALSE;
}


static jboolean OpenMidiOutputCPP(JNIEnv* env, jobject object, jint deviceID) noexcept
{
	return BackendFunctions::OpenMidiOutput(gsl::narrow_cast<int>(deviceID)) ? JNI_TRUE : JNI_FALSE;
}


static void CloseMidiInputCPP(JNIEnv* env, jobject object, jint deviceID)
{
	BackendFunctions::CloseMidiInput(gsl::narrow_cast<int>(deviceID));
}


static void CloseMidiOutputCPP(JNIEnv* env, jobject object, jint deviceID) noexcept
{
	BackendFunctions::CloseMidiOutput(gsl::narrow_cast<int>(deviceID));
}


static void SendMidiDataCPP(JNIEnv* env, jobject object, jint deviceID, jbyteArray data)
{
	if (env == nullptr)
		return;
	std::vector<std::uint8_t> bytes(env->GetArrayLength(data));
	DISABLE_WARNING_REINTERPRET_CAST
	env->GetByteArrayRegion(data, 0, gsl::narrow_cast<jsize>(bytes.size()), reinterpret_cast<jbyte*>(bytes.data()));
	BackendFunctions::SendMidiData(gsl::narrow_cast<int>(deviceID), std::move(bytes));
}


static void SetFiltersCPP(JNIEnv* env, jobject object, jint deviceID, jint noteInputIndex, jobjectArray filters)
{
	if (env != nullptr)
		BackendFunctions::SetNoteInputFilters(deviceID, noteInputIndex, ToStrings(env, filters));
}


/**
 * Safe copier from jintArray to std::array<int, 128>.
 */
inline static bool CopyJIntArray128(JNIEnv* env, jintArray arr, std::array<int, 128>& out)
{
	if (!env || !arr)
		return false;
	const jsize len = env->GetArrayLength(arr);
	if (len != 128)
		return false;

	DISABLE_WARNING_REINTERPRET_CAST
	// False positive
	DISABLE_WARNING_IDENTICAL_SOURCE_DEST
	env->GetIntArrayRegion(arr, 0, 128, reinterpret_cast<jint*>(out.data()));
	return true;
}


static void SetKeyTranslationTableCPP(JNIEnv* env, jobject object, jint deviceID, jint noteInputIndex, jintArray table)
{
	std::array<int, 128> parsed;
	if (CopyJIntArray128(env, table, parsed))
		BackendFunctions::SetNoteInputKeyTranslationTable(deviceID, noteInputIndex, parsed);
}


static void SetVelocityTranslationTableCPP(JNIEnv* env, jobject object, jint deviceID, jint noteInputIndex, jintArray table)
{
	std::array<int, 128> parsed;
	if (CopyJIntArray128(env, table, parsed))
		BackendFunctions::SetNoteInputVelocityTranslationTable(deviceID, noteInputIndex, parsed);
}


/**
 * Callback for custom (keyboard) actions.
 *
 * @param command The ID of the command to execute
 * @param flag    Execution flag, not used
 */
static bool HookCommandProc(int command, int flag)
{
	if (!jvmManager || !jvmManager->IsRunning())
		return false;

	if (openDBMConfigureWindowAccel.accel.cmd != 0 && openDBMConfigureWindowAccel.accel.cmd == command)
	{
		jvmManager->DisplayWindow();
		return true;
	}
	if (openDBMProjectWindowAccel.accel.cmd != 0 && openDBMProjectWindowAccel.accel.cmd == command)
	{
		jvmManager->DisplayProjectWindow();
		return true;
	}
	if (openDBMParameterWindowAccel.accel.cmd != 0 && openDBMParameterWindowAccel.accel.cmd == command)
	{
		jvmManager->DisplayParameterWindow();
		return true;
	}
	if (restartControllersAccel.accel.cmd != 0 && restartControllersAccel.accel.cmd == command)
	{
		jvmManager->RestartControllers();
		return true;
	}
	return false;
}


/**
 * (Windows) message callback of the configuration dialog.
 *
 * @param hwndDlg The handle of the dialog window
 * @param uMsg    The message to handle
 * @param wParam  The int parameter
 * @param lParam  The long parameter
 */
static WDL_DLGRET dlgProc(HWND hwndDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg)
	{
	case WM_INITDIALOG:
	{
		std::string path = jvmManager ? jvmManager->GetJavaHomePath() : "Filled when the dialog is opened again...";
#ifdef _WIN32
		SetDlgItemText(hwndDlg, IDC_JAVA_HOME, stringToWs(path).c_str());
#else
		SetDlgItemText(hwndDlg, IDC_JAVA_HOME, path.c_str());
#endif
		if (jvmManager)
		{
			ShowWindow(GetDlgItem(hwndDlg, IDC_REOPEN_INFO), SW_HIDE);
		}
		else
		{
			ShowWindow(GetDlgItem(hwndDlg, IDC_JAVA_HOME_LBL), SW_HIDE);
			ShowWindow(GetDlgItem(hwndDlg, IDC_JAVA_HOME), SW_HIDE);
			ShowWindow(GetDlgItem(hwndDlg, IDC_BUTTON_CONFIGURE), SW_HIDE);
		}
	}
	break;

	// Display the configuration window
	case WM_COMMAND:
	{
		DISABLE_WARNING_NO_C_STYLE_CONVERSION
		const WORD value = LOWORD(wParam);
		switch (value)
		{
		case IDC_BUTTON_CONFIGURE:
			if (jvmManager && jvmManager->IsRunning())
				jvmManager->DisplayWindow();
			break;
		default:
			// Ignore the rest
			break;
		}
	}
	break;

	default:
		// Ignore the rest
		break;
	}
	return 0;
}


/**
 * Check if Java should run inside of the Reaper process. This was always the case before and can still be activated by
 * adding the following lines to the file reaper-extstate.ini in the Reaper resource folder:
 * [DrivenByMoss]
 * jvm_in_process=1
 *
 * @return True to run it inside of the Reaper process otherwise it is started in its own process
 */
static bool IsJavaInReaperProcess() noexcept
{
	const char* value = GetExtState("DrivenByMoss", "jvm_in_process");
	return value != nullptr && strcmp(value, "1") == 0;
}


/**
 * Start Java inside of the Reaper process.
 */
static void StartJavaInReaperProcess()
{
	std::unique_ptr<JvmManager> manager = std::make_unique<JvmManager>(DEBUG_JAVA);

	// Satisfying C API
	DISABLE_WARNING_REINTERPRET_CAST
	void* functions[18] = {
		reinterpret_cast<void*>(&ProcessNoArgCPP),
		reinterpret_cast<void*>(&ProcessStringArgCPP),
		reinterpret_cast<void*>(&ProcessStringArgsCPP),
		reinterpret_cast<void*>(&ProcessIntArgCPP),
		reinterpret_cast<void*>(&ProcessDoubleArgCPP),
		reinterpret_cast<void*>(&EnableUpdatesCPP),
		reinterpret_cast<void*>(&DelayUpdatesCPP),
		reinterpret_cast<void*>(&ProcessMidiArgCPP),
		reinterpret_cast<void*>(&GetMidiInputsCPP),
		reinterpret_cast<void*>(&GetMidiOutputsCPP),
		reinterpret_cast<void*>(&OpenMidiInputCPP),
		reinterpret_cast<void*>(&OpenMidiOutputCPP),
		reinterpret_cast<void*>(&CloseMidiInputCPP),
		reinterpret_cast<void*>(&CloseMidiOutputCPP),
		reinterpret_cast<void*>(&SendMidiDataCPP),
		reinterpret_cast<void*>(&SetFiltersCPP),
		reinterpret_cast<void*>(&SetKeyTranslationTableCPP),
		reinterpret_cast<void*>(&SetVelocityTranslationTableCPP)
	};

	// Must be available before Java is started since it is already accessed from there
	JvmManager& jvm = *manager;
	jvmManager = std::move(manager);
	jvm.Init(functions);
}


/**
 * Start Java in its own process.
 */
static void StartJavaProcess()
{
	std::unique_ptr<JavaProcess> process = std::make_unique<JavaProcess>(DEBUG_JAVA);
	process->Init();
	jvmManager = std::move(process);
}


/**
 * Callback function for Reaper to create an instance of the extension.
 *
 * @param type_string  Unused
 * @param configString Unused
 * @param errStats     Unused
 */
static IReaperControlSurface* createFunc(const char* type_string, const char* configString, int* errStats)
{
	if (!ENABLE_EXTENSION)
		return nullptr;

	// Note: If the setup dialog is closed with OK, the current surfaceInstance will be destructed but
	// we cannot create a new JVM, since this is only possible once!
	if (ENABLE_JAVA && jvmManager == nullptr)
	{
		if (IsJavaInReaperProcess())
			StartJavaInReaperProcess();
		else
			StartJavaProcess();
	}

	ReaDebug::Log("DrivenByMoss: Creating surface.\n");

	// Note: delete is called from Reaper on shutdown, no need to do it ourselves
	DISABLE_WARNING_DONT_USE_NEW
	gsl::owner<DrivenByMossSurface*> surface = new DrivenByMossSurface(jvmManager, GetMidiOutput);
	surfaceInstance = surface;

	ReaDebug::Log("DrivenByMoss: Surface created.\n");

	return surface;
}

// Callback function for Reaper to create the configuration dialog of the extension
static HWND configFunc(const char* type_string, HWND parent, const char* initConfigString) noexcept
{
	// No way to prevent the LPARAM cast
	DISABLE_WARNING_REINTERPRET_CAST
	return CreateDialogParam(pluginInstanceHandle, MAKEINTRESOURCE(IDD_SURFACEEDIT_DRIVENBYMOSS), parent, dlgProc, reinterpret_cast<LPARAM>(initConfigString));
}

// Description for DrivenByMoss surfaceInstance extension
static reaper_csurf_reg_t drivenbymoss_reg =
{
	"DrivenByMoss4Reaper",
	"DrivenByMoss4Reaper",
	createFunc,
	configFunc,
};


/**
 * Called for all extension sub-tags of the project file to parse additional parameters which are specific to an extension.
 *
 * @param line   The line to parse
 * @param ctx    The project context (not used)
 * @param isUndo Is this called due to an undo operation? (not used)
 * @param reg    Pointer to the registered extension (not used)
 */
static bool ProcessExtensionLine(const char* line, ProjectStateContext* ctx, bool isUndo, struct project_config_extension_t* reg)
{
	ReaDebug::Log("DrivenByMoss: Processing project parameters.\n");

	if (ctx == nullptr)
		return false;

	if (!jvmManager || !jvmManager->IsRunning())
		return false;

	// Parse the line and check if it is valid and belongs to this extension
	LineParser lp(false);
	if (lp.parse(line) || lp.getnumtokens() < 1 || strcmp(lp.gettoken_str(0), "<DRIVEN_BY_MOSS") != 0)
	{
		ReaDebug::Log("DrivenByMoss: Processing project parameters done - none found.\n");
		return false;
	}

	constexpr int LENGTH = 8000;
	std::string data(LENGTH, 0);
	char* dataPointer = &*data.begin();
	while (true)
	{
		if (ctx->GetLine(dataPointer, LENGTH) || lp.parse(dataPointer))
			break;

		const char* token = lp.gettoken_str(0);
		if (token != nullptr)
		{
			std::string tokenStr = token;
			if (!tokenStr.empty() && tokenStr.at(0) == '>')
				break;
		}

		jvmManager->SetFormattedDocumentSettings(data);
	}

	ReaDebug::Log("DrivenByMoss: Processing project parameters done.\n");
	return true;
}


/**
 * Callback for storing additional parameters for the registered extension.
 *
 * @param ctx    The project context (not used)
 * @param isUndo Is this called due to an undo operation? (not used)
 * @param reg    Pointer to the registered extension (not used)
 */
static void SaveExtensionConfig(ProjectStateContext* ctx, bool isUndo, struct project_config_extension_t* reg)
{
	ReaDebug::Log("DrivenByMoss: Saving project settings.\n");

	if (ctx == nullptr)
		return;

	if (!jvmManager)
		return;

	// Returns the last known settings if the Java process is not available, otherwise they would get lost
	std::string line = jvmManager->GetFormattedDocumentSettings();
	if (line.empty() && !jvmManager->IsRunning())
		return;

	ctx->AddLine("<DRIVEN_BY_MOSS");
	ctx->AddLine("%s", line.c_str());
	ctx->AddLine(">");

	ReaDebug::Log("DrivenByMoss: Project settings saved.\n");
}


/**
 * Callback for loading additional parameters for the registered extension.
 *
 * @param isUndo Is this called due to an undo operation? (not used)
 * @param reg    Pointer to the registered extension (not used)
 */
static void BeginLoadProjectState(bool isUndo, struct project_config_extension_t* reg)
{
	ReaDebug::Log("DrivenByMoss: Loading project settings.\n");

	// Called on project load/undo before any (possible) ProcessExtensionLine. NULL is OK too
	// also called on "new project" (wont be followed by ProcessExtensionLine calls in that case)
	// Defaults could be set here but are already set by the controller instances
	if (jvmManager && jvmManager->IsRunning())
		jvmManager->SetDefaultDocumentSettings();

	ReaDebug::Log("DrivenByMoss: Project settings loaded.\n");
}

// Structure for registering the project notification extension
project_config_extension_t pcreg =
{
  ProcessExtensionLine,
  SaveExtensionConfig,
  BeginLoadProjectState,
  nullptr,
};


/**
 * Check if a MIDI message matches one of the filters which also check the 2nd data byte.
 *
 * @param filters The filters (status, data1, data2)
 * @param status The status byte of the message
 * @param data1 The 1st data byte of the message
 * @param data2 The 2nd data byte of the message
 * @return True if one of the filters matches
 */
inline static bool MatchesExactFilter(const std::vector<std::array<unsigned char, 3>>& filters, unsigned char status, unsigned char data1, unsigned char data2) noexcept
{
	for (const auto& filter : filters)
	{
		// Do not use gsl:at for performance reasons!
		DISABLE_WARNING_USE_GSL_AT
		if (filter[0] == status && filter[1] == data1 && filter[2] == data2)
			return true;
	}
	return false;
}


/**
 * Matches the incoming MIDI event against the registered note input filters.
 *
 * @param deviceData The ID of the device to which to match the event
 * @param event The event to match/filter
 */
inline static bool ProcessMidiEvents(const DeviceNoteData& deviceData, MIDI_event_t* event) noexcept
{
	const unsigned char data1 = event->size > 1 ? event->midi_message[1] : 0;
	const unsigned char data2 = event->size > 2 ? event->midi_message[2] : 0;
	if (data1 >= 128 || data2 >= 128)
		return false;

	// Do not use gsl:at for performance reasons!
	DISABLE_WARNING_USE_GSL_AT
	DISABLE_WARNING_ACCESS_ARRAYS_WITH_CONST

	const unsigned char status = event->midi_message[0];
	const int statusType = status & 0xF0;
	const bool isNote = statusType == 0x90 || statusType == 0x80 || statusType == 0xA0;

	for (size_t noteIdx = 0; noteIdx < MAX_NOTE_INPUTS; ++noteIdx)
	{
		// Note: to be 100% correct this would require the creation of a new MIDI event since
		// theoretically multiple note inputs could be present and events could be modified differently
		// If this becomes a use-case it would need to be implemented with a pre-allocated pool or ring 
		// buffer of MIDI_event_t

		if (deviceData.filterMatch[noteIdx][status][data1] || MatchesExactFilter(deviceData.exactFilterMatch[noteIdx], status, data1, data2))
		{
			if (isNote)
			{
				if (deviceData.keyLookup[noteIdx][data1] < 0 || deviceData.velocityLookup[noteIdx][data2] < 0)
					continue;

				event->midi_message[1] = deviceData.keyLookup[noteIdx][data1];
				event->midi_message[2] = deviceData.velocityLookup[noteIdx][data2];
			}

			return true;
		}
	}

	return false;
}


static void OnExit() noexcept
{
	DrivenByMossSurface* surface = surfaceInstance;
	if (surface == nullptr)
		return;
	try
	{
		surface->Shutdown();
	}
	catch (...)
	{
		// Shutdown already catches all exceptions
	}
}


/**
 * Reads the events of a MIDI input and queues them to be sent to Java as well as matching them against
 * the registered note input filters. Only the matches are kept for Reaper. Adds the events from Java
 * intended for Reaper. Called on the audio thread, must neither block nor allocate.
 *
 * @param surface The surface
 * @param deviceID The ID of the MIDI input
 * @param deviceData The note input data of the MIDI input
 */
static void ProcessMidiInput(DrivenByMossSurface& surface, int deviceID, const DeviceNoteData& deviceData) noexcept
{
	// Reaper SDK methods, do not throw
	DISABLE_WARNING_CAN_THROW
	midi_Input* midiin = GetMidiInput(deviceID);
	if (!midiin)
		return;

	MIDI_eventlist* list = midiin->GetReadBuf();
	if (!list)
		return;

	int position = 0;
	int nextPosition = 0;
	MIDI_event_t* event;
	// Copy the events out of the audio thread to be sent to the Java side
	while ((event = list->EnumItems(&nextPosition)) != nullptr)
	{
		const int size = event->size;
		if (size == 0)
		{
			position = nextPosition;
			continue;
		}

		if (size > 3)
		{
			surface.EnqueueIncomingMidi(deviceID, event->midi_message, event->size);
			position = nextPosition;
			continue;
		}

		const uint8_t status = event->midi_message[0];
		// Ignore active sensing
		if (status == 0 || status == 0xFE)
		{
			position = nextPosition;
			continue;
		}

		const uint8_t data1 = (size > 1) ? event->midi_message[1] : 0;
		const uint8_t data2 = (size > 2) ? event->midi_message[2] : 0;
		// Java expects always 3 bytes for short messages
		const uint8_t shortMessage[3] = { status, data1, data2 };
		DISABLE_WARNING_ARRAY_POINTER_DECAY
		surface.EnqueueIncomingMidi(deviceID, shortMessage, 3);
		// Apply note input filters
		if (!ProcessMidiEvents(deviceData, event))
		{
			list->DeleteItem(position);
			nextPosition = position;
		}
		else
			position = nextPosition;
	}

	// Add events to be sent to Reaper
	localMidiEventDispatcher.AddEvents(deviceID, list);
}


/**
 * Audio hook. Processes the events of all active MIDI inputs.
 * The method is called before and after the update of the audio buffer
 *
 * @param isPost True if the call is after the update of the audio buffer
 * @param len    The length of the buffer (not used)
 * @param srate  The sample rate (not used)
 * @param reg    Pointer to the registered audio hook structure (not used)
 */
static void OnAudioBuffer(bool isPost, int len, double srate, struct audio_hook_register_t* reg) noexcept
{
	if (isPost)
		return;
	const SurfaceAccess surface;
	if (!surface.IsAvailable())
		return;

	localMidiEventDispatcher.BeginAudioBuffer();

	const ActiveMidiInputs* midiInputs = midiInputRegistry.BeginAudioBuffer();
	if (midiInputs != nullptr)
	{
		for (const ActiveMidiInput& midiInput : *midiInputs)
			ProcessMidiInput(*surface.operator->(), midiInput.deviceID, *midiInput.noteData);
	}
	midiInputRegistry.EndAudioBuffer();
}


static bool RegisterAccelerator(gaccel_register_t& accelerator, const reaper_plugin_info_t* rec, const char* id, const char* errorMsg) noexcept
{
	if (rec == nullptr)
		return false;
	accelerator.accel.cmd = rec->Register("command_id", (void*)id);
	if (!accelerator.accel.cmd)
	{
		ReaDebug() << "Could not register ID for DrivenByMoss " << errorMsg <<  " action.";
		return false;
	}
	if (!rec->Register("gaccel", &accelerator))
	{
		ReaDebug() << "Could not register DrivenByMoss " << errorMsg << ".";
		return false;
	}
	return true;
}


/**
 * Load the functions of the Reaper API and check that all required ones are available.
 *
 * @param rec The plugin info provided by Reaper
 * @return True if all required functions are available
 */
static bool LoadReaperFunctions(const reaper_plugin_info_t& rec)
{
	const int numMissing = REAPERAPI_LoadAPI(rec.GetFunc);

	if (numMissing > 0)
	{
		int majorVersion{ 0 };
		int minorVersion{ 0 };
		const char* version = GetAppVersion == nullptr ? nullptr : GetAppVersion();
		if (version != nullptr)
		{
			// Version is e.g. "7.55/x64", parse major and minor number
			std::istringstream versionStream(version);
			char separator{ 0 };
			versionStream >> majorVersion >> separator >> minorVersion;
		}

		if (majorVersion < REQUIRED_MAJOR_VERSION || (majorVersion == REQUIRED_MAJOR_VERSION && minorVersion < REQUIRED_MINOR_VERSION))
		{
			if (ShowConsoleMsg != nullptr)
				ReaDebug() << "Requires Reaper " << REQUIRED_MAJOR_VERSION << "." << REQUIRED_MINOR_VERSION << " or later. The extension is not loaded.";
			return false;
		}

		ReaDebug::Log("DrivenByMoss: Some functions of the Reaper API are not available: " + std::to_string(numMissing) + "\n");
	}

	// Make undocumented GetMidiInput and GetMidiOutput functions available
	GetMidiInput = (midi_Input * (*)(int))rec.GetFunc("GetMidiInput");
	if (!GetMidiInput)
	{
		ReaDebug() << "GetMidiInput is not available.";
		return false;
	}
	GetMidiOutput = (midi_Output * (*)(int))rec.GetFunc("GetMidiOutput");
	if (!GetMidiOutput)
	{
		ReaDebug() << "GetMidiOutput is not available.";
		return false;
	}
	return true;
}


// Must be extern to be exported from the DLL
extern "C"
{
	// Defines the entry point for the DLL application.
	// It is always executed after Reaper loaded it, even if the extension is not added in the configuration dialog!
	REAPER_PLUGIN_DLL_EXPORT int REAPER_PLUGIN_ENTRYPOINT(REAPER_PLUGIN_HINSTANCE hInstance, const reaper_plugin_info_t* rec)
	{
		if (!ENABLE_EXTENSION)
			return 0;

		// On shutdown
		if (rec == nullptr)
			return 0;

		// On startup...

		pluginInstanceHandle = hInstance;
		ReaperUtils::mainWindowHandle = rec->hwnd_main;

		if (rec->caller_version != REAPER_PLUGIN_VERSION || rec->GetFunc == nullptr)
			return 0;

		if (!LoadReaperFunctions(*rec))
			return 0;

		// Register extension
		const int result = rec->Register("csurf", &drivenbymoss_reg);
		if (!result)
		{
			ReaDebug() << "Could not instantiate DrivenByMoss surfaceInstance extension.";
			return 0;
		}

		// Note: Do not return 0 from here on. Reaper would unload the library but still call the registered functions

		// Register the shutdown callback
		plugin_register("atexit", (void*)OnExit);

		// Register project notifications
		rec->Register("projectconfig", &pcreg);

		// Register actions
		RegisterAccelerator(openDBMConfigureWindowAccel, rec, "DBM_OPEN_WINDOW_ACTION", "open configuration window");
		RegisterAccelerator(openDBMProjectWindowAccel, rec, "DBM_OPEN_PROJECT_WINDOW_ACTION", "open project window");
		RegisterAccelerator(openDBMParameterWindowAccel, rec, "DBM_OPEN_PARAMETER_WINDOW_ACTION", "parameter mapping window");
		RegisterAccelerator(restartControllersAccel, rec, "RESTART_CONTROLLERS_ACTION", "restart controllers");

		if (!rec->Register("hookcommand", (void*)HookCommandProc))
		{
			ReaDebug() << "Could not register DrivenByMoss action callback.";
		}

		// Register audio hook
		audioHook.userdata1 = nullptr;
		audioHook.userdata2 = nullptr;
		audioHook.input_nch = 0;
		audioHook.output_nch = 0;
		audioHook.GetBuffer = nullptr;
		audioHook.OnAudioBuffer = OnAudioBuffer;
		const int hookResult = Audio_RegHardwareHook(true, &audioHook);
		if (!hookResult)
		{
			ReaDebug() << "AudioHook could not be registered! Controllers will not work.";
		}

		return 1;
	}
};


#ifndef _WIN32 // MAC resources
#include "swell-dlggen.h"
#include "res.rc_mac_dlg"
#include "dllmain.h"
#undef BEGIN
#undef END
#endif
