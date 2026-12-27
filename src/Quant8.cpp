#include "plugin.hpp"
#include "ScaleData.hpp"
#include "ScalaParser.hpp"
#include "MantraBridge.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <osdialog.h>

static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float sanitizef(float v) { return std::isfinite(v) ? v : 0.f; }

static const char* NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

struct Quant8 : Module {
	enum ParamId {
		SCALE_SEL, SCALES_MODE, VOICE_SEL, VOICE_SPLIT, BEHAVIOUR, DIRECTION,
		ROOT_SEL, FINE_TUNE, REF_DEGREE, REF_FREQ, ROOT_CV_ATTEN,
		PARAMS_LEN
	};
	enum InputId { ROOT_CV_IN, DIRECTION_CV_IN, PITCH_IN1, INPUTS_LEN = PITCH_IN1 + 8 };
	enum OutputId { PITCH_OUT1, OUTPUTS_LEN = PITCH_OUT1 + 8 };
	enum LightId { LIGHTS_LEN };

	// Stored editor state.
	int voiceScaleIdx[8] = {0, 0, 0, 0, 0, 0, 0, 0};
	int voiceRootSemi[8] = {0, 0, 0, 0, 0, 0, 0, 0};
	float voiceRootCents[8] = {0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f};
	ScaleData customGlobal;
	ScaleData customVoices[8];
	std::string voiceNames[8];
	std::string statusNote;
	bool renamePending = false;
	int renamePendingVoice = -1;
	std::string renamePendingText;
	rack::WeakPtr<ui::TextField> renameFieldPtr;

	mantra::MantraBridge bridge;
	bool bridgeCapsWritten = false;

	int lastScalesMode = 0;
	int lastVoiceSel = -1;
	bool statusError = false;
	std::string statusLoadedName;
	// Last observed editor params, to clear transient status text on change.
	int lastScaleParam = -1;
	int lastRootParam = -1;
	int lastModeParam = -1;
	int lastVoiceParam = -1;
	bool suppressStatusClear = false;
	void clearTransientStatus() {
		statusError = false;
		statusLoadedName.clear();
		statusNote.clear();
	}

	float effDirectionIdx = 0.f;
	float effRootSemiSnapshot = 0.f;

	int intParam(int id, int lo, int hi) {
		return clamp((int)std::round(sanitizef(params[id].getValue())), lo, hi);
	}
	bool switchOn(int id) { return sanitizef(params[id].getValue()) > 0.5f; }
	static int pitchInput(int ch) { return PITCH_IN1 + ch; }
	static int pitchOutput(int ch) { return PITCH_OUT1 + ch; }

	static std::string sanitizeVoiceName(const std::string& raw) {
		std::string cleaned;
		for (char c : raw) {
			unsigned char uc = (unsigned char)c;
			if (uc < 32 || uc == 127)
				continue;
			cleaned.push_back(c);
		}
		size_t a = 0;
		while (a < cleaned.size() && std::isspace((unsigned char)cleaned[a])) a++;
		size_t b = cleaned.size();
		while (b > a && std::isspace((unsigned char)cleaned[b - 1])) b--;
		cleaned = cleaned.substr(a, b - a);
		if (cleaned.size() > 48) {
			cleaned.resize(48);
			while (!cleaned.empty() && std::isspace((unsigned char)cleaned.back()))
				cleaned.pop_back();
		}
		return cleaned;
	}
	std::string voiceLabel(int v) {
		v = clamp(v, 0, 7);
		return voiceNames[v].empty() ? string::f("Voice %d", v + 1) : voiceNames[v];
	}
	std::string pitchInputName(int v) {
		v = clamp(v, 0, 7);
		return voiceNames[v].empty() ? string::f("Pitch input %d", v + 1) : voiceNames[v] + " pitch input";
	}
	std::string pitchOutputName(int v) {
		v = clamp(v, 0, 7);
		return voiceNames[v].empty() ? string::f("Pitch output %d", v + 1) : voiceNames[v] + " pitch output";
	}
	void refreshVoicePortNames() {
		for (int v = 0; v < 8; v++) {
			if (auto* info = getInputInfo(pitchInput(v)))
				info->name = pitchInputName(v);
			if (auto* info = getOutputInfo(pitchOutput(v)))
				info->name = pitchOutputName(v);
		}
	}
	void commitVoiceRename(int v, const std::string& raw) {
		if (v < 0 || v > 7)
			return;
		std::string n = sanitizeVoiceName(raw);
		if (n == voiceNames[v])
			return;
		json_t* oldJ = toJson();
		voiceNames[v] = n;
		refreshVoicePortNames();
		bridge.setTarget("voice", v + 1, voiceNames[v]);
		bridge.writeNames();
		history::ModuleChange* h = new history::ModuleChange;
		h->name = "rename voice";
		h->moduleId = id;
		h->oldModuleJ = oldJ;
		h->newModuleJ = toJson();
		APP->history->push(h);
		statusError = false;
		statusNote = n.empty() ? string::f("Voice %d name cleared", v + 1)
			: string::f("Voice %d renamed to %s", v + 1, n.c_str());
	}

	// Per-voice scale cache for the audio path (rebuilt only when the
	// voice's scale index or the custom-scale version changes).
	ScaleData cachedScales[8];
	int cachedIdx[8] = {-2, -2, -2, -2, -2, -2, -2, -2};
	int cachedVersion[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
	int customVersion = 0;
	ScaleData& cachedScaleForVoice(int voice) {
		int idx = scaleIdxForVoice(voice);
		if (cachedIdx[voice] != idx || cachedVersion[voice] != customVersion) {
			cachedScales[voice] = effectiveScale(voice);
			cachedIdx[voice] = idx;
			cachedVersion[voice] = customVersion;
		}
		return cachedScales[voice];
	}
	float refFreqHz() {
		return 20.f * std::pow(100.f, clampf(sanitizef(params[REF_FREQ].getValue()), 0.f, 1.f));
	}

	ScaleData effectiveScale(int voice) {
		bool perVoice = intParam(SCALES_MODE, 0, 1) == 1;
		int idx;
		if (perVoice) {
			idx = voiceScaleIdx[voice];
			if (idx == 27 && customVoices[voice].loaded)
				return customVoices[voice];
		} else {
			idx = intParam(SCALE_SEL, 0, 27);
			if (idx == 27 && customGlobal.loaded)
				return customGlobal;
		}
		if (idx < 0 || idx > 26)
			idx = 0;
		ScaleData sc;
		buildFactoryScale(idx, sc);
		return sc;
	}

	bool isAbsoluteFor(int voice, const ScaleData& sc, int scaleIdxUsed) {
		(void)voice;
		(void)sc;
		if (scaleIdxUsed == 26)
			return true;
		return intParam(BEHAVIOUR, 0, 1) == 1;
	}

	int scaleIdxForVoice(int voice) {
		bool perVoice = intParam(SCALES_MODE, 0, 1) == 1;
		return perVoice ? voiceScaleIdx[voice] : intParam(SCALE_SEL, 0, 27);
	}

	float rootSemiForVoice(int voice, float rootCvSemi) {
		bool perVoice = intParam(SCALES_MODE, 0, 1) == 1;
		float rootSemi = perVoice ? (float)voiceRootSemi[voice] : (float)intParam(ROOT_SEL, 0, 11);
		float fineCents = perVoice ? voiceRootCents[voice] : clampf(sanitizef(params[FINE_TUNE].getValue()), -100.f, 100.f);
		float total = rootSemi + fineCents / 100.f + rootCvSemi;
		return total;
	}

	struct ScaleQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			auto* m = dynamic_cast<Quant8*>(module);
			if (!m)
				return "Chromatic, 12 notes";
			bool perVoice = m->intParam(SCALES_MODE, 0, 1) == 1;
			int voice = perVoice ? m->intParam(VOICE_SEL, 0, 7) : 0;
			int idx = m->scaleIdxForVoice(voice);
			if (idx == 27 && !(perVoice ? m->customVoices[voice].loaded : m->customGlobal.loaded))
				return "Custom Scala file: none loaded";
			ScaleData sc = m->effectiveScale(voice);
			int notes = (int)sc.degrees.size() - 1;
			if (notes < 1)
				notes = 1;
			if (idx == 27)
				return string::f("Custom Scala file: %s, %d notes", sc.name.c_str(), notes);
			return string::f("%s, %d notes", sc.name.c_str(), notes);
		}
	};

	struct RootQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			auto* m = dynamic_cast<Quant8*>(module);
			float semi = m ? m->effRootSemiSnapshot : clampf(sanitizef(getValue()), 0.f, 11.f);
			int nearest = (int)std::floor(semi + 0.5f);
			int wrapped = ((nearest % 12) + 12) % 12;
			int cents = (int)std::round((semi - (float)nearest) * 100.f);
			if (cents == 0)
				return NOTE_NAMES[wrapped];
			return string::f("%s %+d cents", NOTE_NAMES[wrapped], cents);
		}
		float getDisplayValue() override {
			auto* m = dynamic_cast<Quant8*>(module);
			return m ? m->effRootSemiSnapshot : clampf(sanitizef(getValue()), 0.f, 11.f);
		}
		void setDisplayValue(float semi) override {
			float s = std::fmod(sanitizef(semi), 12.f);
			if (s < 0.f)
				s += 12.f;
			setValue(clampf(std::round(s), 0.f, 11.f));
		}
	};

	struct DirectionQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			auto* m = dynamic_cast<Quant8*>(module);
			int idx = m ? clamp((int)std::round(m->effDirectionIdx), 0, 2) : clamp((int)std::round(sanitizef(getValue())), 0, 2);
			const char* names[3] = {"Nearest", "Up", "Down"};
			return names[idx];
		}
		float getDisplayValue() override {
			auto* m = dynamic_cast<Quant8*>(module);
			return m ? m->effDirectionIdx : clampf(sanitizef(getValue()), 0.f, 2.f);
		}
		void setDisplayValue(float v) override { setValue(clampf(std::round(sanitizef(v)), 0.f, 2.f)); }
	};

	struct RefDegreeQuantity : ParamQuantity {
		int effIdx() {
			auto* m = dynamic_cast<Quant8*>(module);
			int want = clamp((int)std::round(sanitizef(getValue())), 0, 127);
			if (!m)
				return want;
			int voice = (m->intParam(SCALES_MODE, 0, 1) == 1) ? m->intParam(VOICE_SEL, 0, 7) : 0;
			ScaleData sc = m->effectiveScale(voice);
			int maxIdx = sc.degrees.empty() ? 0 : (int)sc.degrees.size() - 1;
			return clamp(want, 0, maxIdx);
		}
		std::string getDisplayValueString() override { return string::f("Degree %d", effIdx() + 1); }
		float getDisplayValue() override { return (float)effIdx(); }
		void setDisplayValue(float v) override { setValue(clampf(std::round(sanitizef(v)), 0.f, 127.f)); }
	};

	struct RefFreqQuantity : ParamQuantity {
		float baseHz() {
			float v = clampf(sanitizef(getValue()), 0.f, 1.f);
			return 20.f * std::pow(100.f, v);
		}
		std::string getDisplayValueString() override { return string::f("%.3g Hz", (double)baseHz()); }
		float getDisplayValue() override { return baseHz(); }
		void setDisplayValue(float hz) override {
			float h = clampf(sanitizef(hz), 20.f, 2000.f);
			setValue(clampf(std::log(h / 20.f) / std::log(100.f), 0.f, 1.f));
		}
	};

	struct VoiceSelQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			auto* m = dynamic_cast<Quant8*>(module);
			int idx = clamp((int)std::round(sanitizef(getValue())), 0, 7);
			return m ? m->voiceLabel(idx) : string::f("Voice %d", idx + 1);
		}
	};

	Quant8() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam<ScaleQuantity>(SCALE_SEL, 0.f, 27.f, 0.f, "Scale selector");
		getParamQuantity(SCALE_SEL)->snapEnabled = true;
		configSwitch(SCALES_MODE, 0.f, 1.f, 0.f, "Scales mode", {"Global", "Per Voice"});
		configParam<VoiceSelQuantity>(VOICE_SEL, 0.f, 7.f, 0.f, "Voice selector");
		if (auto* pq = getParamQuantity(VOICE_SEL)) { pq->snapEnabled = true; }
		configSwitch(VOICE_SPLIT, 0.f, 1.f, 0.f, "Voice split", {"Off", "On"});
		configSwitch(BEHAVIOUR, 0.f, 1.f, 0.f, "Scale behaviour", {"Repeating", "Absolute"});
		configParam<DirectionQuantity>(DIRECTION, 0.f, 2.f, 0.f, "Quantize direction");
		getParamQuantity(DIRECTION)->snapEnabled = true;
		configParam<RootQuantity>(ROOT_SEL, 0.f, 11.f, 0.f, "Root selector");
		getParamQuantity(ROOT_SEL)->snapEnabled = true;
		configParam(FINE_TUNE, -100.f, 100.f, 0.f, "Fine tune", " cents");
		configParam<RefDegreeQuantity>(REF_DEGREE, 0.f, 127.f, 29.f, "Reference degree");
		getParamQuantity(REF_DEGREE)->snapEnabled = true;
		configParam<RefFreqQuantity>(REF_FREQ, 0.f, 1.f, 0.6712f, "Reference frequency");
		configParam(ROOT_CV_ATTEN, -1.f, 1.f, 1.f, "Root CV attenuverter", "%", -100.f, 100.f);
		const int structural[] = {SCALE_SEL, SCALES_MODE, VOICE_SEL, VOICE_SPLIT, BEHAVIOUR, DIRECTION, ROOT_SEL, REF_DEGREE};
		for (int id : structural)
			paramQuantities[id]->randomizeEnabled = false;

		configInput(ROOT_CV_IN, "Root CV input");
		configInput(DIRECTION_CV_IN, "Direction CV input");
		for (int ch = 0; ch < 8; ch++) {
			configInput(pitchInput(ch), string::f("Pitch input %d", ch + 1));
			configOutput(pitchOutput(ch), string::f("Pitch output %d", ch + 1));
		}
		refreshVoicePortNames();
		initBridge();
	}

	void initBridge() {
		bridge.init(this, "Quant8", "Quant8", "Quant8");
		bridge.renameKinds = {"voice"};
		bridge.invokeActions = {};
		bridge.onRename = [this](const std::string& kind, int index, const std::string& name, int /*contextIndex*/) -> std::string {
			if (kind != "voice")
				throw std::runtime_error("Unknown rename target.");
			int v = index - 1;
			if (v < 0 || v >= 8)
				throw std::runtime_error("Voice out of range.");
			std::string n = sanitizeVoiceName(name);
			if (n == voiceNames[v])
				return n.empty() ? string::f("Voice %d name already cleared.", index) : string::f("Voice %d is already called %s.", index, n.c_str());
			commitVoiceRename(v, n);
			bridge.setTarget("voice", index, voiceNames[v]);
			return n.empty() ? string::f("Cleared voice %d name.", index) : string::f("Renamed voice %d to %s.", index, n.c_str());
		};
		bridge.onInvoke = [](const std::string& /*action*/) -> std::string {
			throw std::runtime_error("No actions are available for this module.");
		};
		syncBridgeNames();
	}

	void syncBridgeNames() {
		for (int v = 0; v < 8; v++)
			bridge.setTarget("voice", v + 1, voiceNames[v]);
		bridge.writeNames();
	}

	int effDirection() {
		if (inputs[DIRECTION_CV_IN].isConnected()) {
			float v = clampf(sanitizef(inputs[DIRECTION_CV_IN].getVoltage()), 0.f, 10.f);
			if (v < 10.f / 3.f)
				return 0;
			if (v < 20.f / 3.f)
				return 1;
			return 2;
		}
		return intParam(DIRECTION, 0, 2);
	}

	float quantizePitch(float inVolts, int voice, float rootCvSemi, int direction) {
		ScaleData& sc = cachedScaleForVoice(voice);
		int idxUsed = scaleIdxForVoice(voice);
		if (isAbsoluteFor(voice, sc, idxUsed)) {
			float refFreq = refFreqHz();
			int refIdx = clamp(intParam(REF_DEGREE, 0, 127), 0, sc.degrees.empty() ? 0 : (int)sc.degrees.size() - 1);
			float freqIn = 261.625565f * std::pow(2.f, inVolts);
			float centsRelRef = 1200.f * std::log2(std::max(freqIn, 1e-6f) / refFreq);
			float outCentsRel = quantizeAbsoluteCents(centsRelRef, sc, refIdx, direction);
			float freqOut = refFreq * std::pow(2.f, outCentsRel / 1200.f);
			float volts = std::log2(std::max(freqOut, 1e-9f) / 261.625565f);
			return clampf(volts, -10.f, 10.f);
		}
		float rootSemi = rootSemiForVoice(voice, rootCvSemi);
		float inCents = inVolts * 1200.f;
		float outCents = quantizeRepeatingCents(inCents - rootSemi * 100.f, sc, direction) + rootSemi * 100.f;
		return clampf(outCents / 1200.f, -10.f, 10.f);
	}

	void onReset(const Module::ResetEvent& e) override {
		Module::onReset(e);
		for (int i = 0; i < 8; i++) {
			voiceScaleIdx[i] = 0;
			voiceRootSemi[i] = 0;
			voiceRootCents[i] = 0.f;
			customVoices[i] = ScaleData();
			voiceNames[i].clear();
		}
		customGlobal = ScaleData();
		customVersion++;
		for (int i = 0; i < 8; i++) {
			cachedIdx[i] = -2;
			cachedVersion[i] = -1;
		}
		lastScalesMode = 0;
		lastVoiceSel = -1;
		statusError = false;
		statusLoadedName.clear();
		statusNote.clear();
		refreshVoicePortNames();
		syncBridgeNames();
		lastScaleParam = -1;
		lastRootParam = -1;
		lastModeParam = -1;
		lastVoiceParam = -1;
		suppressStatusClear = false;
	}

	void process(const ProcessArgs& args) override {
		(void)args;
		// Mode transitions and editor sync for Per Voice storage.
		int scalesMode = intParam(SCALES_MODE, 0, 1);
		int voiceSel = intParam(VOICE_SEL, 0, 7);
		{
			// Clear transient load status when the user changes editor
			// fields; a just-completed Scala load suppresses one pass.
			int curScale = intParam(SCALE_SEL, 0, 27);
			int curRoot = intParam(ROOT_SEL, 0, 11);
			auto changed = [](int cur, int& last) {
				if (last < 0) { last = cur; return false; }
				if (cur != last) { last = cur; return true; }
				return false;
			};
			bool anyChanged = changed(curScale, lastScaleParam);
			anyChanged = changed(curRoot, lastRootParam) || anyChanged;
			anyChanged = changed(scalesMode, lastModeParam) || anyChanged;
			anyChanged = changed(voiceSel, lastVoiceParam) || anyChanged;
			if (anyChanged && !suppressStatusClear)
				clearTransientStatus();
			suppressStatusClear = false;
		}
		if (scalesMode != lastScalesMode) {
			if (scalesMode == 1) {
				// Global -> Per Voice: copy current editor values to all voices.
				int gScale = intParam(SCALE_SEL, 0, 27);
				int gRoot = intParam(ROOT_SEL, 0, 11);
				float gFine = clampf(sanitizef(params[FINE_TUNE].getValue()), -100.f, 100.f);
				for (int v = 0; v < 8; v++) {
					voiceScaleIdx[v] = gScale;
					voiceRootSemi[v] = gRoot;
					voiceRootCents[v] = gFine;
				}
			}
			lastScalesMode = scalesMode;
			lastVoiceSel = -1;
		}
		if (scalesMode == 1 && voiceSel != lastVoiceSel) {
			params[SCALE_SEL].setValue((float)voiceScaleIdx[voiceSel]);
			params[ROOT_SEL].setValue((float)voiceRootSemi[voiceSel]);
			params[FINE_TUNE].setValue(voiceRootCents[voiceSel]);
			lastVoiceSel = voiceSel;
		}
		if (scalesMode == 1) {
			voiceScaleIdx[voiceSel] = intParam(SCALE_SEL, 0, 27);
			voiceRootSemi[voiceSel] = intParam(ROOT_SEL, 0, 11);
			voiceRootCents[voiceSel] = clampf(sanitizef(params[FINE_TUNE].getValue()), -100.f, 100.f);
		}

		int direction = effDirection();
		effDirectionIdx = (float)direction;
		float rootCvSemi = 0.f;
		if (inputs[ROOT_CV_IN].isConnected()) {
			float att = clampf(sanitizef(params[ROOT_CV_ATTEN].getValue()), -1.f, 1.f);
			rootCvSemi = std::round(att * clampf(sanitizef(inputs[ROOT_CV_IN].getVoltage()), -10.f, 10.f));
		}
		{
			int voiceForDisplay = (scalesMode == 1) ? voiceSel : 0;
			effRootSemiSnapshot = rootSemiForVoice(voiceForDisplay, rootCvSemi);
		}

		if (switchOn(VOICE_SPLIT)) {
			int channels = inputs[pitchInput(0)].getChannels();
			for (int v = 0; v < 8; v++) {
				float inVolts;
				if (v < channels) {
					inVolts = sanitizef(inputs[pitchInput(0)].getVoltage(v));
				} else if (isAbsoluteFor(v, cachedScaleForVoice(v), scaleIdxForVoice(v))) {
					// Missing channel in Absolute mode: reference pitch.
					inVolts = std::log2(std::max(refFreqHz(), 1e-6f) / 261.625565f);
				} else {
					inVolts = rootSemiForVoice(v, rootCvSemi) / 12.f;
				}
				outputs[pitchOutput(v)].setChannels(1);
				outputs[pitchOutput(v)].setVoltage(quantizePitch(inVolts, v, rootCvSemi, direction));
			}
		} else {
			for (int ch = 0; ch < 8; ch++) {
				int channels = inputs[pitchInput(ch)].getChannels();
				if (channels < 1)
					channels = 1;
				outputs[pitchOutput(ch)].setChannels(channels);
				for (int c = 0; c < channels; c++) {
					float inVolts = sanitizef(inputs[pitchInput(ch)].getVoltage(c));
					outputs[pitchOutput(ch)].setVoltage(quantizePitch(inVolts, ch, rootCvSemi, direction), c);
				}
			}
		}
	}

	std::string getStatusText() {
		if (statusError)
			return "Scala load failed";
		if (!statusNote.empty())
			return statusNote;
		if (!statusLoadedName.empty())
			return "Loaded " + statusLoadedName;
		bool perVoice = intParam(SCALES_MODE, 0, 1) == 1;
		int voice = perVoice ? intParam(VOICE_SEL, 0, 7) : 0;
		ScaleData sc = effectiveScale(voice);
		const char* dirNames[3] = {"Nearest", "Up", "Down"};
		int dir = clamp((int)std::round(effDirectionIdx), 0, 2);
		if (perVoice)
			return string::f("%s, %s, %s", sc.name.c_str(), voiceLabel(voice).c_str(), dirNames[dir]);
		return string::f("%s, Global, %s", sc.name.c_str(), dirNames[dir]);
	}

	bool loadScalaFromPath(const std::string& path) {
		std::ifstream in(path);
		if (!in)
			return false;
		std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		ScaleData sc;
		std::string err;
		if (!parseScalaText(text, sc, err))
			return false;
		if (sc.name.empty()) {
			size_t slash = path.find_last_of("/\\");
			std::string base = (slash == std::string::npos) ? path : path.substr(slash + 1);
			size_t dot = base.find_last_of('.');
			if (dot != std::string::npos)
				base = base.substr(0, dot);
			sc.name = base;
		}
		suppressStatusClear = true;
		if (intParam(SCALES_MODE, 0, 1) == 1) {
			int v = intParam(VOICE_SEL, 0, 7);
			customVoices[v] = sc;
			voiceScaleIdx[v] = 27;
			params[SCALE_SEL].setValue(27.f);
		} else {
			customGlobal = sc;
			params[SCALE_SEL].setValue(27.f);
		}
		customVersion++;
		statusLoadedName = sc.name;
		statusError = false;
		return true;
	}

	bool saveScalaToPath(const std::string& path) {
		int voice = (intParam(SCALES_MODE, 0, 1) == 1) ? intParam(VOICE_SEL, 0, 7) : 0;
		ScaleData sc = effectiveScale(voice);
		std::ofstream out(path);
		if (!out)
			return false;
		out << formatScalaText(sc);
		return (bool)out;
	}

	json_t* scaleToJson(const ScaleData& sc) {
		if (!sc.loaded)
			return nullptr;
		json_t* o = json_object();
		json_object_set_new(o, "name", json_string(sc.name.c_str()));
		json_object_set_new(o, "period", json_real(sc.period));
		json_t* arr = json_array();
		for (float d : sc.degrees)
			json_array_append_new(arr, json_real(d));
		json_object_set_new(o, "degrees", arr);
		return o;
	}
	bool jsonToScale(json_t* o, ScaleData& sc) {
		if (!o || !json_is_object(o))
			return false;
		ScaleData tmp;
		tmp.loaded = true;
		json_t* nm = json_object_get(o, "name");
		if (nm && json_is_string(nm))
			tmp.name = json_string_value(nm);
		json_t* degs = json_object_get(o, "degrees");
		if (!degs || !json_is_array(degs))
			return false;
		size_t n = json_array_size(degs);
		if (n < 1 || n > 129)
			return false;
		for (size_t i = 0; i < n; i++) {
			json_t* v = json_array_get(degs, i);
			if (!v || !(json_is_real(v) || json_is_integer(v)))
				return false;
			float d = (float)json_number_value(v);
			if (!std::isfinite(d))
				return false;
			tmp.degrees.push_back(d);
		}
		std::sort(tmp.degrees.begin(), tmp.degrees.end());
		tmp.degrees.erase(std::unique(tmp.degrees.begin(), tmp.degrees.end(),
			[](float a, float b) { return std::fabs(a - b) <= 0.001f; }), tmp.degrees.end());
		json_t* per = json_object_get(o, "period");
		tmp.period = (per && (json_is_real(per) || json_is_integer(per))) ? (float)json_number_value(per) : (tmp.degrees.empty() ? 1200.f : tmp.degrees.back());
		if (!(tmp.period > 0.f))
			tmp.period = 1200.f;
		sc = tmp;
		return true;
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_t* vsJ = json_array();
		for (int i = 0; i < 8; i++) {
			json_t* o = json_object();
			json_object_set_new(o, "scaleIdx", json_integer(voiceScaleIdx[i]));
			json_object_set_new(o, "rootSemi", json_integer(voiceRootSemi[i]));
			json_object_set_new(o, "rootCents", json_real(voiceRootCents[i]));
			json_t* cj = scaleToJson(customVoices[i]);
			if (cj)
				json_object_set_new(o, "custom", cj);
			if (!voiceNames[i].empty())
				json_object_set_new(o, "name", json_string(voiceNames[i].c_str()));
			json_array_append_new(vsJ, o);
		}
		json_object_set_new(rootJ, "voices", vsJ);
		json_t* cg = scaleToJson(customGlobal);
		if (cg)
			json_object_set_new(rootJ, "customGlobal", cg);
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		if (!rootJ)
			return;
		json_t* vsJ = json_object_get(rootJ, "voices");
		if (vsJ && json_is_array(vsJ)) {
			size_t n = std::min((size_t)8, json_array_size(vsJ));
			for (size_t i = 0; i < n; i++) {
				json_t* o = json_array_get(vsJ, i);
				if (!o || !json_is_object(o))
					continue;
				json_t* v;
				v = json_object_get(o, "scaleIdx"); if (v && json_is_integer(v)) voiceScaleIdx[i] = clamp((int)json_integer_value(v), 0, 27);
				v = json_object_get(o, "rootSemi"); if (v && json_is_integer(v)) voiceRootSemi[i] = clamp((int)json_integer_value(v), 0, 11);
				v = json_object_get(o, "rootCents"); if (v && (json_is_real(v) || json_is_integer(v))) voiceRootCents[i] = clampf((float)json_number_value(v), -100.f, 100.f);
				v = json_object_get(o, "custom"); if (v) jsonToScale(v, customVoices[i]);
				v = json_object_get(o, "name");
				if (v && json_is_string(v))
					voiceNames[i] = sanitizeVoiceName(json_string_value(v));
			}
		}
		json_t* cg = json_object_get(rootJ, "customGlobal");
		if (cg)
			jsonToScale(cg, customGlobal);
		customVersion++;
		refreshVoicePortNames();
		syncBridgeNames();
		lastScalesMode = intParam(SCALES_MODE, 0, 1);
		lastVoiceSel = -1;
		if (lastScalesMode == 1) {
			int v = intParam(VOICE_SEL, 0, 7);
			params[SCALE_SEL].setValue((float)voiceScaleIdx[v]);
			params[ROOT_SEL].setValue((float)voiceRootSemi[v]);
			params[FINE_TUNE].setValue(voiceRootCents[v]);
			lastVoiceSel = v;
		}
	}
};

struct ReadOnlyTextFieldQ8 : ui::TextField {
	std::string lockedText;
	void setLockedText(const std::string& s) {
		if (lockedText == s)
			return;
		lockedText = s;
		setText(s);
	}
	void step() override {
		if (text != lockedText)
			setText(lockedText);
		ui::TextField::step();
	}
	void onSelectText(const SelectTextEvent& e) override { (void)e; }

	// Read-only status display: never become Rack's selected widget, because
	// while a ui::TextField is selected RackAccess disables its keyboard
	// commands, including Command+Enter for the module menu.
	void onButton(const ButtonEvent& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT) {
			// Consuming with a NULL target makes EventState clear selectedWidget.
			e.consume(NULL);
			return;
		}
		if (e.button == GLFW_MOUSE_BUTTON_RIGHT && e.action == GLFW_PRESS) {
			// Right-clicking a read-only status display opens the module menu.
			if (ModuleWidget* mw = getAncestorOfType<ModuleWidget>()) {
				if (mw->module) {
					mw->createContextMenu();
					e.consume(this);
					return;
				}
			}
		}
		ui::TextField::onButton(e);
	}

	void onSelectKey(const SelectKeyEvent& e) override {
		// If this field was selected earlier, restore the module menu shortcut.
		bool menuKey = e.isKeyCommand(GLFW_KEY_ENTER, RACK_MOD_CTRL)
			|| e.isKeyCommand(GLFW_KEY_KP_ENTER, RACK_MOD_CTRL);
#if defined ARCH_MAC
		menuKey = menuKey || e.isKeyCommand(GLFW_KEY_ENTER, GLFW_MOD_CONTROL)
			|| e.isKeyCommand(GLFW_KEY_KP_ENTER, GLFW_MOD_CONTROL);
#endif
		if (e.action == GLFW_PRESS && menuKey) {
			APP->event->setSelectedWidget(NULL);
			if (ModuleWidget* mw = getAncestorOfType<ModuleWidget>())
				mw->createContextMenu();
			e.consume(this);
			return;
		}
		ui::TextField::onSelectKey(e);
	}
};


struct Quant8Widget : ModuleWidget {
	ReadOnlyTextFieldQ8* statusField = NULL;
	Quant8* mod = NULL;

	Quant8Widget(Quant8* module) {
		setModule(module);
		mod = module;
		setPanel(createPanel(asset::plugin(pluginInstance, "res/Quant8.svg")));

		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Global controls (locked tab order).
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(155.f, 52.f), module, Quant8::SCALE_SEL));
		addParam(createParamCentered<CKSS>(Vec(95.f, 52.f), module, Quant8::SCALES_MODE));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(35.f, 52.f), module, Quant8::VOICE_SEL));
		addParam(createParamCentered<CKSS>(Vec(215.f, 52.f), module, Quant8::VOICE_SPLIT));
		addParam(createParamCentered<CKSS>(Vec(275.f, 52.f), module, Quant8::BEHAVIOUR));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(335.f, 52.f), module, Quant8::DIRECTION));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(35.f, 104.f), module, Quant8::ROOT_SEL));
		addParam(createParamCentered<RoundBlackKnob>(Vec(95.f, 104.f), module, Quant8::FINE_TUNE));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(155.f, 104.f), module, Quant8::REF_DEGREE));
		addParam(createParamCentered<RoundBlackKnob>(Vec(215.f, 104.f), module, Quant8::REF_FREQ));
		addParam(createParamCentered<RoundBlackKnob>(Vec(275.f, 104.f), module, Quant8::ROOT_CV_ATTEN));
		addInput(createInputCentered<PJ301MPort>(Vec(335.f, 104.f), module, Quant8::ROOT_CV_IN));
		addInput(createInputCentered<PJ301MPort>(Vec(395.f, 104.f), module, Quant8::DIRECTION_CV_IN));

		statusField = createWidget<ReadOnlyTextFieldQ8>(Vec(60.f, 164.f));
		statusField->box.size = Vec(300.f, 20.f);
		statusField->placeholder = "Scale status";
		if (module)
			statusField->setLockedText(module->getStatusText());
		addChild(statusField);

		for (int ch = 0; ch < 8; ch++) {
			float x = 28.f + (float)ch * 49.f;
			addInput(createInputCentered<PJ301MPort>(Vec(x, 224.f), module, Quant8::pitchInput(ch)));
		}
		for (int ch = 0; ch < 8; ch++) {
			float x = 28.f + (float)ch * 49.f;
			addOutput(createOutputCentered<PJ301MPort>(Vec(x, 284.f), module, Quant8::pitchOutput(ch)));
		}

	}

	void step() override {
		ModuleWidget::step();
		if (mod) {
			if (mod->renamePending && !mod->renameFieldPtr.get()) {
				int v = mod->renamePendingVoice;
				std::string txt = mod->renamePendingText;
				mod->renamePending = false;
				mod->renameFieldPtr.set(NULL);
				mod->commitVoiceRename(v, txt);
			}
			if (!mod->bridgeCapsWritten && !mod->bridge.moduleId().empty()) {
				mod->bridge.writeCaps();
				mod->syncBridgeNames();
				mod->bridgeCapsWritten = true;
			}
			mod->bridge.step(system::getTime());
		}
		if (statusField && mod) {
			std::string s = mod->getStatusText();
			if (s != statusField->lockedText)
				statusField->setLockedText(s);
		}
	}

	void appendContextMenu(Menu* menu) override {
		Quant8* m = dynamic_cast<Quant8*>(module);
		if (!m)
			return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem("Load Scala file...", "", [=]() {
			osdialog_filters* filters = osdialog_filters_parse("Scala scale:scl");
			char* pathC = osdialog_file(OSDIALOG_OPEN, NULL, NULL, filters);
			osdialog_filters_free(filters);
			if (!pathC)
				return;
			std::string path = pathC;
			std::free(pathC);
			// Validate first; only a successful parse enters history.
			ScaleData probe;
			std::string err;
			{
				std::ifstream in(path);
				if (!in) {
					m->statusError = true;
					return;
				}
				std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
				if (!parseScalaText(text, probe, err)) {
					m->statusError = true;
					return;
				}
			}
			json_t* oldJ = m->toJson();
			m->loadScalaFromPath(path);
			history::ModuleChange* h = new history::ModuleChange;
			h->name = "load Scala file";
			h->moduleId = m->id;
			h->oldModuleJ = oldJ;
			h->newModuleJ = m->toJson();
			APP->history->push(h);
			m->lastScalesMode = m->intParam(Quant8::SCALES_MODE, 0, 1);
		}));
		menu->addChild(createMenuItem("Save Scala file...", "", [=]() {
			osdialog_filters* filters = osdialog_filters_parse("Scala scale:scl");
			char* pathC = osdialog_file(OSDIALOG_SAVE, NULL, "Quant8-scale.scl", filters);
			osdialog_filters_free(filters);
			if (!pathC)
				return;
			std::string path = pathC;
			std::free(pathC);
			m->saveScalaToPath(path);
		}));
		menu->addChild(new MenuSeparator);

		// Rename the voice currently chosen by the Voice selector: an inline
		// text field in the menu (RackAccess presents menu text fields as its
		// own native Edit dialogue).
		{
			int selVoice = m->intParam(Quant8::VOICE_SEL, 0, 7);
			struct VoiceNameField : ui::TextField {
				Quant8* module = nullptr;
				int voice = -1;
				void onChange(const ChangeEvent& e) override {
					ui::TextField::onChange(e);
					if (module) {
						module->renamePending = true;
						module->renamePendingVoice = voice;
						module->renamePendingText = text;
						module->renameFieldPtr = this;
					}
				}
				void onSelectKey(const event::SelectKey& e) override {
					if (e.action == GLFW_PRESS && (e.key == GLFW_KEY_ENTER || e.key == GLFW_KEY_KP_ENTER)) {
						if (module && voice >= 0) {
							module->renamePending = false;
							module->commitVoiceRename(voice, text);
						}
						ui::MenuOverlay* overlay = getAncestorOfType<ui::MenuOverlay>();
						if (overlay) overlay->requestDelete();
						e.consume(this);
						return;
					}
					if (e.action == GLFW_PRESS && e.key == GLFW_KEY_ESCAPE) {
						if (module)
							module->renamePending = false;
						ui::MenuOverlay* overlay = getAncestorOfType<ui::MenuOverlay>();
						if (overlay) overlay->requestDelete();
						e.consume(this);
						return;
					}
					ui::TextField::onSelectKey(e);
				}
			};
			VoiceNameField* nameField = new VoiceNameField;
			nameField->box.size.x = 220.f;
			nameField->module = m;
			nameField->voice = selVoice;
			nameField->text = m->voiceNames[selVoice];
			nameField->placeholder = string::f("Rename Voice %d", selVoice + 1);
			menu->addChild(nameField);
		}
	}
};

Model* modelQuant8 = createModel<Quant8, Quant8Widget>("Quant8");
