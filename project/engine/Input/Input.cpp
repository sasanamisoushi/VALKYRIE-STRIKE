#include "Input.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <externals/imgui/imgui.h>

namespace {
	constexpr SHORT kControllerStickDeadZone = 12000;
	constexpr BYTE kControllerTriggerThreshold = 50;

	size_t ToIndex(PlayerAction action) {
		return static_cast<size_t>(action);
	}
}


Input *Input::GetInstance() {
	static Input instance;
	return &instance;
}

void Input::Initialize(WinApp* winApp) {

	//WinAppのインスタンスを記録
	winApp_ = winApp;

	HRESULT result;



	//DirectInputの初期化
	result = DirectInput8Create(
		winApp->GetHinstance(), DIRECTINPUT_VERSION, IID_IDirectInput8,
		(void **)&directInput, nullptr);
	assert(SUCCEEDED(result));

	//キーボードデバイスの生成
	result = directInput->CreateDevice(GUID_SysKeyboard, &keyboard, NULL);
	assert(SUCCEEDED(result));

	//入力データの形式のセット
	result = keyboard->SetDataFormat(&c_dfDIKeyboard);//標準形式
	assert(SUCCEEDED(result));

	//排他制御レベルのセット
	result = keyboard->SetCooperativeLevel(winApp->GetHwnd(), DISCL_FOREGROUND | DISCL_NONEXCLUSIVE | DISCL_NOWINKEY);
	assert(SUCCEEDED(result));

	// ===========================
	// マウスデバイスの初期化
	// ===========================
	result = directInput->CreateDevice(GUID_SysMouse, &mouse_, NULL);
	if (SUCCEEDED(result)) {
		result = mouse_->SetDataFormat(&c_dfDIMouse);        // 標準マウス形式
		if (SUCCEEDED(result)) {
			// DISCL_NONEXCLUSIVE: 他のアプリとマウスを共有する（ImGuiと共存できる）
			result = mouse_->SetCooperativeLevel(winApp->GetHwnd(), DISCL_FOREGROUND | DISCL_NONEXCLUSIVE);
		}
	}

	ResetPlayerActionBindings();
	LoadPlayerActionBindings();
	SetMouseCursorClipEnabled(false);
}

void Input::Update() {

	//前回のキー入力を保持
	memcpy(keyPre, key, sizeof(key));

	//キーボード情報の取得開始
	keyboard->Acquire();
	//全キーの入力情報を取得する
	keyboard->GetDeviceState(sizeof(key), key);

	controllerStatePre_ = controllerState_;
	ZeroMemory(&controllerState_, sizeof(controllerState_));
	isControllerConnected_ = XInputGetState(0, &controllerState_) == ERROR_SUCCESS;
	if (!isControllerConnected_) {
		ZeroMemory(&controllerStatePre_, sizeof(controllerStatePre_));
	}

	// ===========================
	// マウス入力の更新
	// ===========================
	// 前フレームの状態を保存
	mouseStatePre_ = mouseState_;
	if (WinApp::IsCodexDemoInputEnabled()) {
		// Codex デモ版は DirectInput ではなく、WinApp が受け取った Windows
		// メッセージを使う。これにより自動操作環境と実機の入力経路を分離できる。
		uint8_t buttons[4] = {};
		ZeroMemory(&mouseState_, sizeof(mouseState_));
		WinApp::ConsumeCodexDemoMouseState(mouseState_.lX, mouseState_.lY, buttons);
		for (size_t index = 0; index < 4; ++index) {
			mouseState_.rgbButtons[index] = buttons[index];
		}
	} else if (mouse_) {
		// マウス情報の取得
		mouse_->Acquire();
		HRESULT hr = mouse_->GetDeviceState(sizeof(DIMOUSESTATE), &mouseState_);
		if (FAILED(hr)) {
			// 取得失敗（フォーカス喪失など）は差分をゼロにする
			mouseState_.lX = 0;
			mouseState_.lY = 0;
			mouseState_.lZ = 0;
		}
	}
	ApplyMouseCursorClip();

}

bool Input::PushKey(BYTE keyNumber) {

	//指定キーを押していればtrueを返す
	if (key[keyNumber]) {
		return true;
	}

	return false;
}

bool Input::TriggerKey(BYTE keyNumber) {

	//前回のキー入力を保持
	if (!keyPre[keyNumber] && key[keyNumber]) {
		return true;
	}


	return false;
}

StickState Input::GetControllerLeftStick() const {
	if (!isControllerConnected_) return {};
	float x = static_cast<float>(controllerState_.Gamepad.sThumbLX);
	float y = static_cast<float>(controllerState_.Gamepad.sThumbLY);
	constexpr float deadzone = static_cast<float>(XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
	float magnitude = std::sqrt(x * x + y * y);
	if (magnitude <= deadzone) return {};
	float normalizedMagnitude = (std::min)(1.0f, (magnitude - deadzone) / (32767.0f - deadzone));
	return { (x / magnitude) * normalizedMagnitude, (y / magnitude) * normalizedMagnitude };
}

StickState Input::GetControllerRightStick() const {
	if (!isControllerConnected_) return {};
	float x = static_cast<float>(controllerState_.Gamepad.sThumbRX);
	float y = static_cast<float>(controllerState_.Gamepad.sThumbRY);
	constexpr float deadzone = static_cast<float>(XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
	float magnitude = std::sqrt(x * x + y * y);
	if (magnitude <= deadzone) return {};
	float normalizedMagnitude = (std::min)(1.0f, (magnitude - deadzone) / (32767.0f - deadzone));
	return { (x / magnitude) * normalizedMagnitude, (y / magnitude) * normalizedMagnitude };
}

float Input::GetControllerLeftTrigger() const {
	if (!isControllerConnected_) return 0.0f;
	BYTE val = controllerState_.Gamepad.bLeftTrigger;
	if (val <= XINPUT_GAMEPAD_TRIGGER_THRESHOLD) return 0.0f;
	return static_cast<float>(val - XINPUT_GAMEPAD_TRIGGER_THRESHOLD) / (255.0f - XINPUT_GAMEPAD_TRIGGER_THRESHOLD);
}

float Input::GetControllerRightTrigger() const {
	if (!isControllerConnected_) return 0.0f;
	BYTE val = controllerState_.Gamepad.bRightTrigger;
	if (val <= XINPUT_GAMEPAD_TRIGGER_THRESHOLD) return 0.0f;
	return static_cast<float>(val - XINPUT_GAMEPAD_TRIGGER_THRESHOLD) / (255.0f - XINPUT_GAMEPAD_TRIGGER_THRESHOLD);
}

bool Input::PushControllerButton(WORD button) const {
	if (!isControllerConnected_) return false;
	return (controllerState_.Gamepad.wButtons & button) != 0;
}

bool Input::TriggerControllerButton(WORD button) const {
	if (!isControllerConnected_) return false;
	return (controllerState_.Gamepad.wButtons & button) != 0 &&
	       (controllerStatePre_.Gamepad.wButtons & button) == 0;
}

bool Input::PushControllerInput(ControllerInput input) const {
	return IsControllerInputPressed(input, false);
}

bool Input::TriggerControllerInput(ControllerInput input) const {
	return IsControllerInputPressed(input, false) && !IsControllerInputPressed(input, true);
}

bool Input::PushAction(PlayerAction action) const {
	const PlayerActionBinding &binding = GetActionBinding(action);
	return (binding.keyboardKey != 0 && key[binding.keyboardKey] != 0) ||
		IsControllerInputPressed(binding.controllerInput, false) ||
		IsMouseInputPressed(binding.mouseInput, false);
}

bool Input::TriggerAction(PlayerAction action) const {
	const PlayerActionBinding &binding = GetActionBinding(action);
	const bool keyboardTriggered = binding.keyboardKey != 0 &&
		keyPre[binding.keyboardKey] == 0 && key[binding.keyboardKey] != 0;
	return keyboardTriggered ||
		(IsControllerInputPressed(binding.controllerInput, false) &&
			!IsControllerInputPressed(binding.controllerInput, true)) ||
		(IsMouseInputPressed(binding.mouseInput, false) &&
			!IsMouseInputPressed(binding.mouseInput, true));
}

const PlayerActionBinding& Input::GetActionBinding(PlayerAction action) const {
	return playerActionBindings_[ToIndex(action)];
}

void Input::SetKeyboardBinding(PlayerAction action, BYTE keyNumber) {
	playerActionBindings_[ToIndex(action)].keyboardKey = keyNumber;
}

void Input::SetControllerBinding(PlayerAction action, ControllerInput input) {
	playerActionBindings_[ToIndex(action)].controllerInput = input;
}

void Input::SetMouseBinding(PlayerAction action, MouseInput input) {
	playerActionBindings_[ToIndex(action)].mouseInput = input;
}

void Input::ResetPlayerActionBindings() {
	for (PlayerActionBinding &binding : playerActionBindings_) {
		binding = {};
	}
	auto bind = [this](PlayerAction action, BYTE keyNumber, ControllerInput controllerInput,
		MouseInput mouseInput = MouseInput::None) {
		playerActionBindings_[ToIndex(action)] = { keyNumber, controllerInput, mouseInput };
	};
	// 基本移動・推進
	bind(PlayerAction::MoveForward, DIK_W, ControllerInput::RightTrigger);      // RT: 前進 / 加速（ブースト）
	bind(PlayerAction::MoveBackward, DIK_S, ControllerInput::LeftTrigger);       // LT: 後退 / 減速（ブレーキ）
	bind(PlayerAction::MoveUp, DIK_SPACE, ControllerInput::A);                   // A: 上昇
	bind(PlayerAction::MoveDown, DIK_LSHIFT, ControllerInput::LeftThumb);        // L3 (LeftThumb): 下降
	
	// 姿勢・カメラ・視点移動
	bind(PlayerAction::TurnLeft, DIK_LEFT, ControllerInput::RightStickLeft);     // 右スティック←: 視点/旋回左
	bind(PlayerAction::TurnRight, DIK_RIGHT, ControllerInput::RightStickRight);  // 右スティック→: 視点/旋回右
	bind(PlayerAction::PitchUp, DIK_UP, ControllerInput::LeftStickUp);           // 左スティック↑: ピッチUp
	bind(PlayerAction::PitchDown, DIK_DOWN, ControllerInput::LeftStickDown);     // 左スティック↓: ピッチDown
	bind(PlayerAction::RollLeft, DIK_TAB, ControllerInput::LeftStickLeft);       // 左スティック←: ロール左
	bind(PlayerAction::RollRight, DIK_X, ControllerInput::LeftStickRight);       // 左スティック→: ロール右
	
	// ガウォーク/バトロイド時のストレイフ（横移動） / ファイター時のロール・旋回
	bind(PlayerAction::DodgeLeft, DIK_A, ControllerInput::LeftStickLeft);        // 左スティック←: ガウォーク時左移動
	bind(PlayerAction::DodgeRight, DIK_D, ControllerInput::LeftStickRight);      // 左スティック→: ガウォーク時右移動
	
	// 戦闘・ロックオン
	bind(PlayerAction::NormalFire, 0, ControllerInput::RightBumper, MouseInput::LeftButton);  // RB: メイン射撃
	bind(PlayerAction::HomingFire, 0, ControllerInput::LeftBumper, MouseInput::RightButton);  // LB: ホーミングミサイル
	bind(PlayerAction::LockToggle, DIK_Q, ControllerInput::RightThumb);                       // Q/R3: 自動ロックオン ON/OFF
	bind(PlayerAction::LockRelease, DIK_E, ControllerInput::None);                            // E: ロックオン対象変更
	
	// ガード・歌・必殺技
	bind(PlayerAction::Guard, DIK_B, ControllerInput::B);                                     // B: ガード
	bind(PlayerAction::Song, DIK_V, ControllerInput::X);                                      // X: 歌システム発動
	bind(PlayerAction::SpecialAttack, DIK_F, ControllerInput::Back);                          // Back: SP必殺技
	bind(PlayerAction::Melee, DIK_C, ControllerInput::None);
	
	// 変形（十字キー）
	bind(PlayerAction::TransformFighter, DIK_1, ControllerInput::DPadUp);                     // 十字↑: ファイター
	bind(PlayerAction::TransformGerwalk, DIK_2, ControllerInput::DPadRight);                  // 十字→: ガウォーク
	bind(PlayerAction::TransformBattroid, DIK_3, ControllerInput::DPadDown);                  // 十字↓: バトロイド
}

void Input::SavePlayerActionBindings() const {
	std::ofstream output("resources/input_bindings.cfg", std::ios::trunc);
	if (!output.is_open()) {
		return;
	}
	for (size_t index = 0; index < playerActionBindings_.size(); ++index) {
		const PlayerActionBinding &binding = playerActionBindings_[index];
		output << index << ' ' << static_cast<int>(binding.keyboardKey) << ' '
			<< static_cast<int>(binding.controllerInput) << ' '
			<< static_cast<int>(binding.mouseInput) << '\n';
	}
}

void Input::LoadPlayerActionBindings() {
	std::ifstream input("resources/input_bindings.cfg");
	if (!input.is_open()) {
		return;
	}
	std::string line;
	while (std::getline(input, line)) {
		std::istringstream lineStream(line);
		int actionIndex = 0;
		int keyNumber = 0;
		int controllerInput = 0;
		int mouseInput = 0;
		if (!(lineStream >> actionIndex >> keyNumber >> controllerInput)) {
			continue;
		}
		// 旧形式 (アクション / キー / コントローラー) の設定も読み込める。
		// 旧形式の場合は、初期設定のマウス割り当てを残す。
		const bool hasMouseBinding = static_cast<bool>(lineStream >> mouseInput);
		if (actionIndex < 0 || actionIndex >= static_cast<int>(PlayerAction::Count) ||
			keyNumber < 0 || keyNumber > 255 ||
			controllerInput < 0 || controllerInput >= static_cast<int>(ControllerInput::Count) ||
			(hasMouseBinding && (mouseInput < 0 || mouseInput >= static_cast<int>(MouseInput::Count)))) {
			continue;
		}
		PlayerActionBinding &binding = playerActionBindings_[static_cast<size_t>(actionIndex)];
		binding.keyboardKey = static_cast<BYTE>(keyNumber);
		binding.controllerInput = static_cast<ControllerInput>(controllerInput);
		if (hasMouseBinding) {
			binding.mouseInput = static_cast<MouseInput>(mouseInput);
		}
	}
}

bool Input::IsControllerInputPressed(ControllerInput input, bool previousState) const {
	if (input == ControllerInput::None || (!isControllerConnected_ && !previousState)) {
		return false;
	}
	const XINPUT_GAMEPAD &gamepad = (previousState ? controllerStatePre_ : controllerState_).Gamepad;
	switch (input) {
	case ControllerInput::A: return (gamepad.wButtons & XINPUT_GAMEPAD_A) != 0;
	case ControllerInput::B: return (gamepad.wButtons & XINPUT_GAMEPAD_B) != 0;
	case ControllerInput::X: return (gamepad.wButtons & XINPUT_GAMEPAD_X) != 0;
	case ControllerInput::Y: return (gamepad.wButtons & XINPUT_GAMEPAD_Y) != 0;
	case ControllerInput::LeftBumper: return (gamepad.wButtons & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0;
	case ControllerInput::RightBumper: return (gamepad.wButtons & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0;
	case ControllerInput::Back: return (gamepad.wButtons & XINPUT_GAMEPAD_BACK) != 0;
	case ControllerInput::Start: return (gamepad.wButtons & XINPUT_GAMEPAD_START) != 0;
	case ControllerInput::LeftThumb: return (gamepad.wButtons & XINPUT_GAMEPAD_LEFT_THUMB) != 0;
	case ControllerInput::RightThumb: return (gamepad.wButtons & XINPUT_GAMEPAD_RIGHT_THUMB) != 0;
	case ControllerInput::DPadUp: return (gamepad.wButtons & XINPUT_GAMEPAD_DPAD_UP) != 0;
	case ControllerInput::DPadDown: return (gamepad.wButtons & XINPUT_GAMEPAD_DPAD_DOWN) != 0;
	case ControllerInput::DPadLeft: return (gamepad.wButtons & XINPUT_GAMEPAD_DPAD_LEFT) != 0;
	case ControllerInput::DPadRight: return (gamepad.wButtons & XINPUT_GAMEPAD_DPAD_RIGHT) != 0;
	case ControllerInput::LeftTrigger: return gamepad.bLeftTrigger >= kControllerTriggerThreshold;
	case ControllerInput::RightTrigger: return gamepad.bRightTrigger >= kControllerTriggerThreshold;
	case ControllerInput::LeftStickUp: return gamepad.sThumbLY >= kControllerStickDeadZone;
	case ControllerInput::LeftStickDown: return gamepad.sThumbLY <= -kControllerStickDeadZone;
	case ControllerInput::LeftStickLeft: return gamepad.sThumbLX <= -kControllerStickDeadZone;
	case ControllerInput::LeftStickRight: return gamepad.sThumbLX >= kControllerStickDeadZone;
	case ControllerInput::RightStickUp: return gamepad.sThumbRY >= kControllerStickDeadZone;
	case ControllerInput::RightStickDown: return gamepad.sThumbRY <= -kControllerStickDeadZone;
	case ControllerInput::RightStickLeft: return gamepad.sThumbRX <= -kControllerStickDeadZone;
	case ControllerInput::RightStickRight: return gamepad.sThumbRX >= kControllerStickDeadZone;
	default: return false;
	}
}

bool Input::IsMouseInputPressed(MouseInput input, bool previousState) const {
	if (input == MouseInput::None) {
		return false;
	}
	const DIMOUSESTATE &state = previousState ? mouseStatePre_ : mouseState_;
	switch (input) {
	case MouseInput::LeftButton: return (state.rgbButtons[0] & 0x80) != 0;
	case MouseInput::RightButton: return (state.rgbButtons[1] & 0x80) != 0;
	case MouseInput::MiddleButton: return (state.rgbButtons[2] & 0x80) != 0;
	case MouseInput::Button4: return (state.rgbButtons[3] & 0x80) != 0;
	case MouseInput::WheelUp: return state.lZ > 0;
	case MouseInput::WheelDown: return state.lZ < 0;
	default: return false;
	}
}

const char* Input::GetPlayerActionName(PlayerAction action) {
	static constexpr const char *names[] = {
		"前進 / 加速", "後退 / 減速", "上昇", "下降", "左旋回", "右旋回",
		"上向き", "下向き", "左ロール", "右ロール", "ガード",
		"ファイター形態", "ガウォーク形態", "バトロイド形態", "左回避", "右回避",
		"近接攻撃", "通常射撃", "ホーミング射撃", "自動ロックオン ON/OFF", "ロックオン対象変更",
		"必殺技(SP攻撃)", "歌"
	};
	const size_t index = ToIndex(action);
	return index < std::size(names) ? names[index] : "不明な操作";
}

const char* Input::GetControllerInputName(ControllerInput input) {
	static constexpr const char *names[] = {
		"なし", "A", "B", "X", "Y", "LB", "RB", "Back", "Start", "Lスティック押込", "Rスティック押込",
		"十字↑", "十字↓", "十字←", "十字→", "LT", "RT",
		"Lスティック↑", "Lスティック↓", "Lスティック←", "Lスティック→",
		"Rスティック↑", "Rスティック↓", "Rスティック←", "Rスティック→"
	};
	const size_t index = static_cast<size_t>(input);
	return index < std::size(names) ? names[index] : "なし";
}

const char* Input::GetMouseInputName(MouseInput input) {
	static constexpr const char *names[] = {
		"なし", "左クリック", "右クリック", "中クリック", "サイドボタン", "ホイール↑", "ホイール↓"
	};
	const size_t index = static_cast<size_t>(input);
	return index < std::size(names) ? names[index] : "なし";
}

std::string Input::GetKeyboardKeyName(BYTE keyNumber) {
	switch (keyNumber) {
	case 0: return "なし";
	case DIK_W: return "W"; case DIK_A: return "A"; case DIK_S: return "S"; case DIK_D: return "D";
	case DIK_Q: return "Q"; case DIK_E: return "E"; case DIK_B: return "B"; case DIK_C: return "C";
	case DIK_F: return "F"; case DIK_G: return "G"; case DIK_V: return "V"; case DIK_X: return "X";
	case DIK_1: return "1"; case DIK_2: return "2"; case DIK_3: return "3";
	case DIK_SPACE: return "Space"; case DIK_LSHIFT: return "Left Shift";
	case DIK_UP: return "上キー"; case DIK_DOWN: return "下キー"; case DIK_LEFT: return "左キー"; case DIK_RIGHT: return "右キー";
	case DIK_TAB: return "Tab";
	default: return "Key " + std::to_string(static_cast<int>(keyNumber));
	}
}

bool Input::PushMouseButton(int button) const {
	if (button < 0 || button > 3) return false;
	return (mouseState_.rgbButtons[button] & 0x80) != 0;
}

bool Input::TriggerMouseButton(int button) const {
	if (button < 0 || button > 3) return false;
	return ((mouseState_.rgbButtons[button] & 0x80) != 0) &&
	       ((mouseStatePre_.rgbButtons[button] & 0x80) == 0);
}

bool Input::GetMouseClientPosition(POINT& position) const {
	if (!winApp_ || !winApp_->GetHwnd()) {
		return false;
	}

	POINT screenPosition{};
	if (!GetCursorPos(&screenPosition) || !ScreenToClient(winApp_->GetHwnd(), &screenPosition)) {
		return false;
	}

	RECT clientRect{};
	if (!GetClientRect(winApp_->GetHwnd(), &clientRect) ||
		clientRect.right <= clientRect.left || clientRect.bottom <= clientRect.top) {
		return false;
	}

	position.x = (std::clamp)(screenPosition.x, clientRect.left, clientRect.right - 1);
	position.y = (std::clamp)(screenPosition.y, clientRect.top, clientRect.bottom - 1);
	return true;
}

bool Input::GetMouseAimClientPosition(POINT& position) const {
	if (!GetMouseClientPosition(position)) return false;
	if (!isCenteredAimCursorAreaEnabled_) return true;
	RECT clientRect{};
	if (!GetClientRect(winApp_->GetHwnd(), &clientRect)) return true;
	const LONG centerX = clientRect.left + (clientRect.right - clientRect.left) / 2;
	const LONG centerY = clientRect.top + (clientRect.bottom - clientRect.top) / 2;
	const LONG halfWidth = (std::max)(1L, static_cast<LONG>((clientRect.right - clientRect.left) * centeredAimCursorWidthRatio_ * 0.5f));
	const LONG halfHeight = (std::max)(1L, static_cast<LONG>((clientRect.bottom - clientRect.top) * centeredAimCursorHeightRatio_ * 0.5f));
	position.x = (std::clamp)(position.x, centerX - halfWidth, centerX + halfWidth - 1);
	position.y = (std::clamp)(position.y, centerY - halfHeight, centerY + halfHeight - 1);
	return true;
}

bool Input::GetCenteredAimCursorAxes(float& x, float& y) const {
	x = 0.0f;
	y = 0.0f;
	if (!isCenteredAimCursorAreaEnabled_ || !winApp_) return false;
	POINT position{};
	if (!GetMouseAimClientPosition(position)) return false;
	RECT clientRect{};
	if (!GetClientRect(winApp_->GetHwnd(), &clientRect)) return false;
	const LONG width = clientRect.right - clientRect.left;
	const LONG height = clientRect.bottom - clientRect.top;
	if (width <= 0 || height <= 0) return false;
	const float centerX = static_cast<float>(clientRect.left) + static_cast<float>(width) * 0.5f;
	const float centerY = static_cast<float>(clientRect.top) + static_cast<float>(height) * 0.5f;
	const float halfWidth = (std::max)(1.0f, static_cast<float>(width) * centeredAimCursorWidthRatio_ * 0.5f);
	const float halfHeight = (std::max)(1.0f, static_cast<float>(height) * centeredAimCursorHeightRatio_ * 0.5f);
	x = (std::clamp)((static_cast<float>(position.x) - centerX) / halfWidth, -1.0f, 1.0f);
	y = (std::clamp)((static_cast<float>(position.y) - centerY) / halfHeight, -1.0f, 1.0f);
	return true;
}

void Input::SetMouseCursorClipEnabled(bool enabled) {
	if (isMouseCursorClipEnabled_ == enabled) {
		return;
	}

	isMouseCursorClipEnabled_ = enabled;
	if (enabled && isCenteredAimCursorAreaEnabled_ && winApp_ &&
		GetForegroundWindow() == winApp_->GetHwnd() && !IsIconic(winApp_->GetHwnd())) {
		RECT clientRect{};
		if (GetClientRect(winApp_->GetHwnd(), &clientRect)) {
			POINT center{ (clientRect.left + clientRect.right) / 2, (clientRect.top + clientRect.bottom) / 2 };
			if (ClientToScreen(winApp_->GetHwnd(), &center)) SetCursorPos(center.x, center.y);
		}
	}
	ApplyMouseCursorClip();
}

void Input::SetCenteredAimCursorArea(bool enabled, float widthRatio, float heightRatio) {
	const float clampedWidthRatio = (std::clamp)(widthRatio, 0.1f, 1.0f);
	const float clampedHeightRatio = (std::clamp)(heightRatio, 0.1f, 1.0f);
	const bool changed = isCenteredAimCursorAreaEnabled_ != enabled ||
		centeredAimCursorWidthRatio_ != clampedWidthRatio || centeredAimCursorHeightRatio_ != clampedHeightRatio;
	isCenteredAimCursorAreaEnabled_ = enabled;
	centeredAimCursorWidthRatio_ = clampedWidthRatio;
	centeredAimCursorHeightRatio_ = clampedHeightRatio;
	if (changed && isMouseCursorClipEnabled_) ApplyMouseCursorClip();
}

void Input::SetMouseCursorClipRect(float minX, float minY, float maxX, float maxY) {
	RECT rect{
		static_cast<LONG>(minX),
		static_cast<LONG>(minY),
		static_cast<LONG>(maxX),
		static_cast<LONG>(maxY)
	};

	hasMouseCursorClipRect_ = rect.right > rect.left && rect.bottom > rect.top;
	if (hasMouseCursorClipRect_) {
		mouseCursorClipRect_ = rect;
	}
	ApplyMouseCursorClip();
}

void Input::ClearMouseCursorClipRect() {
	hasMouseCursorClipRect_ = false;
	ApplyMouseCursorClip();
}

void Input::ApplyMouseCursorClip() {
	if (!winApp_) {
		return;
	}

#ifdef ENABLE_IMGUI
	if (ImGui::GetCurrentContext()) {
		ImGuiIO &io = ImGui::GetIO();
		if (io.WantCaptureMouse) {
			if (isMouseCursorClipped_) {
				ClipCursor(nullptr);
				isMouseCursorClipped_ = false;
			}
			return;
		}
	}
#endif

	const HWND hwnd = winApp_->GetHwnd();
	const bool canClip =
		isMouseCursorClipEnabled_ &&
		hwnd != nullptr &&
		GetForegroundWindow() == hwnd &&
		!IsIconic(hwnd);

	if (!canClip) {
		if (isMouseCursorClipped_) {
			ClipCursor(nullptr);
			isMouseCursorClipped_ = false;
		}
		return;
	}

	RECT clipRect{};
	if (hasMouseCursorClipRect_) {
		clipRect = mouseCursorClipRect_;
	} else if (!GetClientMouseCursorClipRect(clipRect)) {
		if (isMouseCursorClipped_) {
			ClipCursor(nullptr);
			isMouseCursorClipped_ = false;
		}
		return;
	}

	if (clipRect.right <= clipRect.left || clipRect.bottom <= clipRect.top) {
		return;
	}

	if (ClipCursor(&clipRect)) {
		isMouseCursorClipped_ = true;
	}
}

bool Input::GetClientMouseCursorClipRect(RECT& rect) const {
	if (!winApp_ || !winApp_->GetHwnd()) {
		return false;
	}

	RECT clientRect{};
	if (!GetClientRect(winApp_->GetHwnd(), &clientRect)) {
		return false;
	}

	POINT leftTop{ clientRect.left, clientRect.top };
	POINT rightBottom{ clientRect.right, clientRect.bottom };
	if (isCenteredAimCursorAreaEnabled_) {
		const LONG centerX = (leftTop.x + rightBottom.x) / 2;
		const LONG centerY = (leftTop.y + rightBottom.y) / 2;
		const LONG halfWidth = (std::max)(1L, static_cast<LONG>((rightBottom.x - leftTop.x) * centeredAimCursorWidthRatio_ * 0.5f));
		const LONG halfHeight = (std::max)(1L, static_cast<LONG>((rightBottom.y - leftTop.y) * centeredAimCursorHeightRatio_ * 0.5f));
		leftTop = { centerX - halfWidth, centerY - halfHeight };
		rightBottom = { centerX + halfWidth, centerY + halfHeight };
	}
	if (!ClientToScreen(winApp_->GetHwnd(), &leftTop) ||
		!ClientToScreen(winApp_->GetHwnd(), &rightBottom)) {
		return false;
	}

	rect = { leftTop.x, leftTop.y, rightBottom.x, rightBottom.y };
	return rect.right > rect.left && rect.bottom > rect.top;
}
