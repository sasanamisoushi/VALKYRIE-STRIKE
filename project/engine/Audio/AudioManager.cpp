#include "AudioManager.h"
#include <fstream>
#include <cassert>
#include <cstring>
#include <limits>
#include <Windows.h>
#include "engine/base/StringUtility.h"
#include <vector>
#include <algorithm>

#pragma comment(lib,"Mfplat.lib")
#pragma comment(lib,"Mfreadwrite.lib")
#pragma comment(lib,"mfuuid.lib")

using namespace Microsoft::WRL;


namespace CG2::Engine {
std::unique_ptr<AudioManager> AudioManager::instance = nullptr;

AudioManager *AudioManager::GetInstance() {
    if (instance == nullptr) {
        instance = std::make_unique<AudioManager>(ConstructionKey{});
    }
    return instance.get();
}

void AudioManager::Finalize() {
	if (masterVoice_) {
		masterVoice_->DestroyVoice();
		masterVoice_ = nullptr;
	}
	xAudio2_.Reset();

	if (mfInitialized_) {
		MFShutdown();
		mfInitialized_ = false;
	}
	if (comInitialized_) {
		CoUninitialize();
		comInitialized_ = false;
	}

	instance.reset();
}

void AudioManager::Initialize() {
	auto logFailure = [](const char* step, HRESULT hr) {
		char buf[256];
		sprintf_s(buf, "[AudioManager] Initialize failed at %s (HRESULT: 0x%08X). Continuing without audio.\n",
			step, static_cast<unsigned int>(hr));
		OutputDebugStringA(buf);
	};

	// COMの初期化（既に別モデルで初期化済みの RPC_E_CHANGED_MODE は継続可）
	HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	if (SUCCEEDED(hr)) {
		comInitialized_ = true;
	} else if (hr != RPC_E_CHANGED_MODE) {
		logFailure("CoInitializeEx", hr);
		return;
	}

	// Media Foundation の初期化
	hr = MFStartup(MF_VERSION);
	if (SUCCEEDED(hr)) {
		mfInitialized_ = true;
	} else {
		logFailure("MFStartup", hr);
	}

	// XAudio2 の初期化
	hr = XAudio2Create(&xAudio2_, 0, XAUDIO2_DEFAULT_PROCESSOR);
	if (FAILED(hr) || !xAudio2_) {
		logFailure("XAudio2Create", hr);
		xAudio2_.Reset();
		return;
	}

	// マスターボイスの生成（オーディオ出力機器が無い環境では失敗し得る）
	hr = xAudio2_->CreateMasteringVoice(&masterVoice_);
	if (FAILED(hr) || !masterVoice_) {
		logFailure("CreateMasteringVoice", hr);
		masterVoice_ = nullptr;
		xAudio2_.Reset();
		return;
	}

	masterVoice_->SetVolume(masterVolume_);
}

void AudioManager::SetMasterVolume(float volume) {
	masterVolume_ = (std::clamp)(volume, 0.0f, 1.0f);
	if (masterVoice_) {
		masterVoice_->SetVolume(masterVolume_);
	}
}

SoundData AudioManager::LoadWave(const std::string &filename) {
	auto fail = [&filename](const char* reason) {
		OutputDebugStringA((std::string("[AudioManager] WAV load failed (") + reason + "): " + filename + "\n").c_str());
		return SoundData{};
	};
	std::ifstream file(filename, std::ios::binary);
	if (!file) {
		return fail("file open");
	}

	RiffHeader riff{};
	if (!file.read(reinterpret_cast<char*>(&riff), sizeof(riff)) ||
		std::memcmp(riff.chunk.id, "RIFF", 4) != 0 || std::memcmp(riff.type, "WAVE", 4) != 0) {
		return fail("RIFF header");
	}

	FormatChunk format{};
	if (!file.read(reinterpret_cast<char*>(&format.chunk), sizeof(format.chunk)) ||
		std::memcmp(format.chunk.id, "fmt ", 4) != 0 ||
		format.chunk.size < static_cast<int32_t>(sizeof(WAVEFORMATEX) - sizeof(WORD)) ||
		format.chunk.size > static_cast<int32_t>(sizeof(format.fmt)) ||
		!file.read(reinterpret_cast<char*>(&format.fmt), format.chunk.size)) {
		return fail("format chunk");
	}
	if (format.chunk.size & 1) {
		file.seekg(1, std::ios::cur);
	}
	if (!file || format.fmt.nChannels == 0 || format.fmt.nSamplesPerSec == 0) {
		return fail("wave format");
	}

	ChunkHeader data{};
	while (file.read(reinterpret_cast<char*>(&data), sizeof(data))) {
		if (data.size < 0) {
			return fail("chunk size");
		}
		if (std::memcmp(data.id, "data", 4) == 0) {
			break;
		}
		file.seekg(static_cast<std::streamoff>(data.size) + (data.size & 1), std::ios::cur);
	}
	if (!file || std::memcmp(data.id, "data", 4) != 0 || data.size <= 0) {
		return fail("data chunk");
	}

	const std::streampos dataStart = file.tellg();
	file.seekg(0, std::ios::end);
	if (!file || file.tellg() - dataStart < static_cast<std::streamoff>(data.size)) {
		return fail("truncated data");
	}
	file.seekg(dataStart);
	std::vector<BYTE> buffer(static_cast<size_t>(data.size));
	if (!file.read(reinterpret_cast<char*>(buffer.data()), data.size)) {
		return fail("data read");
	}

	SoundData soundData{};
	soundData.wfex = format.fmt;
	soundData.buffer = std::move(buffer);
	return soundData;
}

SoundData AudioManager::LoadAudio(const std::string &filename) {
	auto fail = [&filename](const char* reason) {
		OutputDebugStringA((std::string("[AudioManager] Audio load failed (") + reason + "): " + filename + "\n").c_str());
		return SoundData{};
	};

	if (!mfInitialized_) {
		return fail("Media Foundation not initialized");
	}

	// stringをwstringに変換
	CG2::Engine::StringUtility su;
	std::wstring wFilename = su.ConvertString(filename);

	// SourceReaderを作成
	ComPtr<IMFSourceReader> pReader; 
	HRESULT hr = MFCreateSourceReaderFromURL(wFilename.c_str(), nullptr, &pReader);
	if (FAILED(hr) || !pReader) {
		return fail("source reader");
	}

	//オーディオストリームだけを選択
	if (FAILED(pReader->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE)) ||
		FAILED(pReader->SetStreamSelection((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE))) {
		return fail("audio stream");
	}

	//出力フォーマットをPCMに指定
	ComPtr<IMFMediaType> pPartialType;
	if (FAILED(MFCreateMediaType(&pPartialType)) || !pPartialType ||
		FAILED(pPartialType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) ||
		FAILED(pPartialType->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM))) {
		return fail("PCM media type");
	}
	hr = pReader->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, pPartialType.Get());
	if (FAILED(hr)) {
		return fail("set media type");
	}

	//設定後の正確なフォーマット情報を取得
	ComPtr<IMFMediaType> pUncompressedAudioTYpe;
	hr = pReader->GetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, &pUncompressedAudioTYpe);
	if (FAILED(hr) || !pUncompressedAudioTYpe) {
		return fail("current media type");
	}

	//XAudio2で使える　WAVEFORMATEX 形式に変換
	struct WaveFormatDeleter {
		void operator()(WAVEFORMATEX* format) const noexcept { CoTaskMemFree(format); }
	};
	WAVEFORMATEX *rawFormat = nullptr;
	UINT32 formatSize = 0;
	hr = MFCreateWaveFormatExFromMFMediaType(pUncompressedAudioTYpe.Get(), &rawFormat, &formatSize);
	std::unique_ptr<WAVEFORMATEX, WaveFormatDeleter> wavFormat(rawFormat);
	if (FAILED(hr) || !wavFormat || formatSize < sizeof(WAVEFORMATEX) - sizeof(WORD)) {
		return fail("wave format");
	}

	//データをすべて読み込む
	std::vector<BYTE> audioData;
	while (true) {
		DWORD flags = 0;
		ComPtr<IMFSample> pSample;
		hr = pReader->ReadSample((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, nullptr, &pSample);
		if (FAILED(hr) || (flags & MF_SOURCE_READERF_ERROR)) {
			return fail("read sample");
		}

		//最後まで読み込んだら終了
		if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
			break;
		}

		if (pSample) {
			ComPtr<IMFMediaBuffer> pBuffer;
			hr = pSample->ConvertToContiguousBuffer(&pBuffer);
			if (FAILED(hr) || !pBuffer) {
				return fail("sample buffer");
			}

			BYTE *pAudioData = nullptr;
			DWORD currentLength = 0;
			hr = pBuffer->Lock(&pAudioData, nullptr, &currentLength);
			if (FAILED(hr)) {
				return fail("lock buffer");
			}
			if (currentLength > 0 && !pAudioData) {
				pBuffer->Unlock();
				return fail("empty sample buffer");
			}

			//読み込んだデータを配列に追加
			if (currentLength > 0) {
				audioData.insert(audioData.end(), pAudioData, pAudioData + currentLength);
			}

			if (FAILED(pBuffer->Unlock())) {
				return fail("unlock buffer");
			}
		}
	}
	if (audioData.empty()) {
		return fail("empty audio data");
	}

	//戻り値用のデータを構築
	SoundData soundData = {};
	std::memcpy(&soundData.wfex, wavFormat.get(), (std::min)(static_cast<size_t>(formatSize), sizeof(soundData.wfex)));
	soundData.wfex.cbSize = 0;
	soundData.buffer = std::move(audioData);

	return soundData;
}

IXAudio2SourceVoice *AudioManager::PlayWave(const SoundData &soundData, bool loop) {
	if (!xAudio2_ || !masterVoice_ || soundData.buffer.empty() ||
		soundData.buffer.size() > (std::numeric_limits<UINT32>::max)() ||
		soundData.wfex.nChannels == 0 || soundData.wfex.nSamplesPerSec == 0) {
		return nullptr;
	}

	//波形ファーマットを元にSourceVoiceの生成
	IXAudio2SourceVoice *pSourceVoice = nullptr;
	HRESULT result = xAudio2_->CreateSourceVoice(&pSourceVoice, &soundData.wfex);
	if (FAILED(result) || !pSourceVoice) {
		return nullptr;
	}

	//再生する波形データの設定
	XAUDIO2_BUFFER buf{};
	buf.pAudioData = soundData.buffer.data();
	buf.AudioBytes = static_cast<UINT32>(soundData.buffer.size());
	buf.Flags = XAUDIO2_END_OF_STREAM;

	if (loop) {
		buf.LoopCount = XAUDIO2_LOOP_INFINITE; // ループ再生
	}

	//波形データ
	result = pSourceVoice->SubmitSourceBuffer(&buf);
	if (FAILED(result)) {
		pSourceVoice->DestroyVoice();
		return nullptr;
	}

	//再生開始
	result = pSourceVoice->Start(0);
	if (FAILED(result)) {
		pSourceVoice->DestroyVoice();
		return nullptr;
	}

	return pSourceVoice;

}

void AudioManager::UnloadWave(SoundData &soundData) {
	// vectorの機能を使ってメモリを解放
	soundData.buffer.clear();
	soundData.buffer.shrink_to_fit();
	soundData.wfex = {};
}
}
