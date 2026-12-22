#pragma once
class WorldObject;
struct SceneObject;

enum SoundCategory { MUSIC, EFFECT };
enum class SoundSpatialization { Default, NonSpatial };

// miniaudio forward declaration:
struct ma_sound;

struct SoundDef {
	bool loop = false;
	SoundCategory category = SoundCategory::MUSIC;
	// miniaudio entries:
	ma_sound* masound = nullptr;
};


class Sound
{
public:
	Sound(ShadedPathEngine& s) : engine(s) {
		Log("Sound c'tor\n");
	}
	~Sound(void);
	void init(bool playJingle = true);
	void addWorldObject(WorldObject* wo);
	void addSceneObject(SceneObject* so);
	std::unordered_map<std::string, SoundDef> sounds;
	// engine jingle:
	inline static const std::string SHADED_PATH_JINGLE_FILE = "shaded_path_jingle.ogg";
	inline static const std::string SHADED_PATH_JINGLE = "shaded_path_jingle";
private:
	std::wstring project_filename;
	//std::vector<WorldObject*> audibleWorldObjects;  // index used instead of passing WorldObject down to sound class
	std::vector<SceneObject*> audibleSceneObjects;  // index used instead of passing SceneObject down to sound class


	int numDoNothingFrames = 0;
	bool recalculateSound();
	ShadedPathEngine& engine;
	// only run methods if initialized - immediately return otherwise
	bool initialized = false;
public:
	// update sounds with respect to world position
	void Update(Camera* camera);
	void openSoundFile(std::string soundFileName, std::string id, bool loop = false);
	// Music is non-spatial by default; effects can opt out of spatialization.
	// If already playing, the sound is restarted. Delay is in milliseconds.
	void playSound(std::string id, SoundCategory category = EFFECT, float volume = 1.0f, uint32_t delayMS = 0,
		SoundSpatialization spatialization = SoundSpatialization::Default);
	// set rolloff to modify how sound fades with distance. default value is 1.0f
    void setSoundRolloff(std::string id, float rolloff);
	void lowBackgroundMusicVolume(bool volumeDown = true);
	void changeSound(WorldObject* wo, std::string soundId);
	void changeSound(SceneObject* so, std::string soundId);
    bool enabled = false;
};
