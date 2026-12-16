#include "AnimationEvents.h"
#include "TKRE.h"
#include "Menu.h"


namespace
{
	enum class DODGE_FOOTSTEP_TYPE : std::uint32_t
	{
		NONE = 0x00,
		JUMP_DOWN,
		JUMP_UP,
		SPRINT_R,
		SPRINT_L,
	};
	enum FIXED_ACTOR_MOVEMENT_TYPE : std::uint32_t
	{
		kWalk = 0,
		kRun = 1,
		kSprint = 2,
		kSneak = 3,
		kSwim = 4,

		kTotal = 5
	};

	bool IsInDodge(RE::Actor* act)
	{
		bool bIsDodging = false;
		if (act && act->GetGraphVariableBool("bIsDodging", bIsDodging) && bIsDodging)
			return bIsDodging;
		return bIsDodging;
	}
	void CreateDetectionEvent(RE::Actor* act, const RE::SOUND_LEVEL soundLevel)
	{
		if (!act)
			return;
		const auto& runtimeData = act->GetActorRuntimeData();
		if (runtimeData.currentProcess) {
			const auto level = RE::AIFormulas::GetSoundLevelValue(soundLevel);
			runtimeData.currentProcess->SetActorsDetectionEvent(act, act->data.location, level, act);
			
		}		
	}
	RE::BGSMaterialType* GetActorUnderMaterialFromCharacterControl(RE::Actor* act)
	{
		if (act) {
			auto cell = act->GetParentCell();
			auto ctrl = act->GetCharController();
			if (cell && ctrl) {
				if (ctrl->context.currentState == RE::hkpCharacterStateTypes::kOnGround) {
					if (act->IsInWater()) {
						return RE::BGSMaterialType::GetMaterialType(RE::MATERIAL_ID::kWater);
					}
					if (RE::MATERIAL_ID::kNone != ctrl->surfaceMaterial) {
						return RE::BGSMaterialType::GetMaterialType(ctrl->surfaceMaterial);
					}
					if (cell->GetRuntimeData().cellLand) {
						auto land = cell->GetRuntimeData().cellLand;
						if (land && land->loadedData) {
							// 1. セルの原点座標（世界座標系）を計算
							float cellX = 0.0f;
							float cellY = 0.0f;
							if (cell->GetCoordinates()) {
								cellX = cell->GetCoordinates()->cellX * 4096.0f;
								cellY = cell->GetCoordinates()->cellY * 4096.0f;
							}

							// 2. プレイヤーの世界座標を取得
							RE::NiPoint3 playerPos = act->GetPosition();

							// 3. セル内のローカル相対座標に変換
							float localX = playerPos.x - cellX;
							float localY = playerPos.y - cellY;

							// 3. どのクアッド（0:南西, 1:南東, 2:北西, 3:北東）にいるかを判定
							// セルの中心（2048）を基準に分ける
							int quadIndex = 0;
							if (localX >= 2048.0f && localY < 2048.0f)
								quadIndex = 1;  // 南東
							if (localX < 2048.0f && localY >= 2048.0f)
								quadIndex = 2;  // 北西
							if (localX >= 2048.0f && localY >= 2048.0f)
								quadIndex = 3;  // 北東

							RE::TESLandTexture* targetTexture = nullptr;
							if (land->loadedData->quadTextures[quadIndex][0]) {
								targetTexture = land->loadedData->quadTextures[quadIndex][0];
							}
							else if (land->loadedData->defQuadTextures[quadIndex]) {
								// ブレンドがなければデフォルトのクアッドテクスチャを使用
								targetTexture = land->loadedData->defQuadTextures[quadIndex];
							}

							// 6. テクスチャからマテリアルIDを引き抜く
							if (targetTexture && targetTexture->materialType) {
								//spdlog::info("From Cell position -> materialID : {:d}", static_cast<std::uint32_t>(targetTexture->materialType->materialID));
								return targetTexture->materialType;
							}
						}
					}
				}
			}
		}
		return nullptr;
	}
	void SetImpactEffect(const DODGE_FOOTSTEP_TYPE type, RE::Actor* act)
	{
		if (act && act->Is3DLoaded() && IsInDodge(act)) {
			std::string nodeName;
			std::string footStepName;
			switch (type) {
			case DODGE_FOOTSTEP_TYPE::JUMP_DOWN:
				footStepName = "jumpDown";
				nodeName = "NPC R Foot [Rft ]";
				break;
			case DODGE_FOOTSTEP_TYPE::JUMP_UP:
				footStepName = "JumpUp";
				nodeName = "NPC R Foot [Rft ]";
				break;
			case DODGE_FOOTSTEP_TYPE::SPRINT_R:
				footStepName = "FootSprintRight";
				nodeName = "NPC R Foot [Rft ]";
				break;
			case DODGE_FOOTSTEP_TYPE::SPRINT_L:
				footStepName = "FootSprintLeft";
				nodeName = "NPC L Foot [Lft ]";
				break;
			default:
				return;
			}
			if (nodeName.empty() || footStepName.empty())
				return;
		
			auto boots = act->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kFeet);
			if (!boots)
				boots = act->GetSkin(RE::BGSBipedObjectForm::BipedObjectSlot::kFeet);
			if (boots) {
				auto bootsAddon = boots->GetArmorAddonByMask(act->GetRace(), RE::BGSBipedObjectForm::BipedObjectSlot::kFeet);
				auto Set = bootsAddon ? bootsAddon->footstepSet : nullptr;
				if (Set) {
					auto movement = FIXED_ACTOR_MOVEMENT_TYPE::kSprint;
					if (Set->entries[FIXED_ACTOR_MOVEMENT_TYPE::kSprint].empty() && !Set->entries[FIXED_ACTOR_MOVEMENT_TYPE::kRun].empty())
						movement = FIXED_ACTOR_MOVEMENT_TYPE::kRun;
					for (auto footStep : Set->entries[movement]) {
						if (footStep && 0 == _stricmp(footStep->tag.c_str(), footStepName.c_str()) && footStep->impactSet) {

							auto material = GetActorUnderMaterialFromCharacterControl(act);
							if (material) {
								auto it = footStep->impactSet->impactMap.find(material);
								if (it != footStep->impactSet->impactMap.end() && it->second && it->second->sound1) {
									auto avo = act->Get3D1(false);
									auto manager = RE::BGSImpactManager::GetSingleton();
									if (manager && avo) {
										RE::BGSImpactManager::ImpactSoundData sound;
										sound.impactData = it->second;
										sound.position = &act->data.location;
										sound.objectToFollow = avo;
										sound.sound1 = nullptr;
										sound.sound2 = nullptr;
										sound.playSound1 = true;
										sound.playSound2 = true;
										sound.lowPriority = false;
										sound.pool = nullptr;

										[[maybe_unused]] bool bSucces = false;
										bSucces = manager->PlayImpactDataSounds(sound);
										if (bSucces && RE::SOUND_LEVEL::kSilent != it->second->data.soundLevel) {
											CreateDetectionEvent(act, it->second->data.soundLevel);
										}
										//spdlog::info("PlayImpactDataSounds : {}", bSucces);
									}
								}
							}
							return;
						}
					}
				}
			}

		}
	}	
}
animEventHandler& animEventHandler::GetSingleton()
{
	static animEventHandler singleton;
	return singleton;
}
void animEventHandler::Register(const bool bNewGame)
{
	if (!bNewGame) {
		EventControl(ANIMGRAPH_ADD);
		EventControl(MENU_OPEN_CLOSE_REMOVE);
	}
	else {
		EventControl(ANIMGRAPH_REMOVE);
		EventControl(MENU_OPEN_CLOSE_ADD);
	}
}
static bool AddAnimationGraphEventSink(RE::Actor* a_actor, RE::BSTEventSink<RE::BSAnimationGraphEvent>* a_sink)
{
	if (!a_actor || !a_sink)
		return false;

	RE::BSAnimationGraphManagerPtr graphManager;
	a_actor->GetAnimationGraphManager(graphManager);

	if (!graphManager || graphManager->graphs.empty())
		return false;

	for (const auto& animationGraph : graphManager->graphs) {
		if (!animationGraph)
			continue;

		const auto eventSource = animationGraph->GetEventSource<RE::BSAnimationGraphEvent>();
		if (!eventSource)
			continue;

		RE::BSSpinLockGuard locker(eventSource->lock);

		if (std::find(eventSource->sinks.begin(), eventSource->sinks.end(), a_sink) != eventSource->sinks.end() ||
			std::find(eventSource->pendingRegisters.begin(), eventSource->pendingRegisters.end(), a_sink) != eventSource->pendingRegisters.end()) {
			eventSource->AddEventSink(a_sink);
			return true;
		}
	}

	const auto& animationGraph = graphManager->graphs.front();
	if (!animationGraph)
		return false;

	const auto eventSource = animationGraph->GetEventSource<RE::BSAnimationGraphEvent>();
	if (!eventSource)
		return false;

	eventSource->AddEventSink(a_sink);
	return true;
}
static bool RemoveAnimationGraphEventSink(RE::Actor* a_actor, RE::BSTEventSink<RE::BSAnimationGraphEvent>* a_sink)
{
	if (!a_actor || !a_sink)
		return false;

	RE::BSAnimationGraphManagerPtr graphManager;
	if (!a_actor->GetAnimationGraphManager(graphManager) || !graphManager)
		return false;

	bool removed = false;

	for (const auto& animationGraph : graphManager->graphs) {
		if (!animationGraph)
			continue;

		const auto eventSource = animationGraph->GetEventSource<RE::BSAnimationGraphEvent>();
		if (!eventSource)
			continue;

		RE::BSSpinLockGuard locker(eventSource->lock);

		if (std::find(eventSource->sinks.begin(), eventSource->sinks.end(), a_sink) != eventSource->sinks.end() ||
			std::find(eventSource->pendingRegisters.begin(), eventSource->pendingRegisters.end(), a_sink) != eventSource->pendingRegisters.end()) {
			eventSource->RemoveEventSink(a_sink);
			removed = true;
		}
	}

	return removed;
}
void animEventHandler::EventControl(const std::uint32_t index)
{
	using EVENT = animEventHandler::EVENT_INDEX;
	switch (index) {
	case EVENT::ANIMGRAPH_ADD:
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			if (AddAnimationGraphEventSink(player, this)) {
				spdlog::info("AddAnimationGraphEventSink");
			}
		}
		break;
	case EVENT::ANIMGRAPH_REMOVE:
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			if (RemoveAnimationGraphEventSink(player, this)) {
				spdlog::info("RemoveAnimationGraphEventSink");
			}
		}
		break;
	case EVENT::MENU_OPEN_CLOSE_ADD:
		{
			auto ui = RE::UI::GetSingleton();
			if (ui) {
				auto eventSource = ui->GetEventSource<RE::MenuOpenCloseEvent>();
				if (eventSource) {
					eventSource->AddEventSink(this);
					spdlog::info("Add MenuOpenCloseEventSink");					
				}
			}
		}
		break;
	case EVENT::MENU_OPEN_CLOSE_REMOVE:
		{
			auto ui = RE::UI::GetSingleton();
			if (ui) {
				auto eventSource = ui->GetEventSource<RE::MenuOpenCloseEvent>();
				if (eventSource) {
					eventSource->RemoveEventSink(this);
					spdlog::info("Remove MenuOpenCloseEventSink");
				}
			}			
		}
		break;
	}
}
RE::BSEventNotifyControl animEventHandler::ProcessEvent(const RE::BSAnimationGraphEvent* a_event, RE::BSTEventSource<RE::BSAnimationGraphEvent>*)
{
	if (!a_event || !a_event->holder)
		return RE::BSEventNotifyControl::kContinue;

	if (a_event->tag == "TKDR_DodgeStart") {
		TKRE::applyDodgeCost();
	}
	else if (Settings::GetSingleton().EnableDodgeFootStepSound && 0 == _stricmp(a_event->tag.c_str(), "pie")) {
		//spdlog::info("Name : {}, PayLoad : {}, Tag : {}", a_event->holder->GetName(), a_event->payload.c_str(), a_event->tag.c_str());
		auto act = a_event->holder->As<RE::Actor>();
		if (act) {
			//spdlog::info("payload : {}", a_event->payload.c_str());
			if (a_event->payload == "TKDDodgeJumpUp") {
				SetImpactEffect(DODGE_FOOTSTEP_TYPE::JUMP_UP, act);
			}
			else if (a_event->payload == "TKDDodgeJumpDown") {				
				SetImpactEffect(DODGE_FOOTSTEP_TYPE::JUMP_DOWN, act);
			}
			else if (a_event->payload == "TKDDodgeStepR") {				
				SetImpactEffect(DODGE_FOOTSTEP_TYPE::SPRINT_R, act);
			}
			else if (a_event->payload == "TKDDodgeStepL") {				
				SetImpactEffect(DODGE_FOOTSTEP_TYPE::SPRINT_L, act);
			}			
		}
	}
	return RE::BSEventNotifyControl::kContinue;
}
RE::BSEventNotifyControl animEventHandler::ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*)
{
	if (!a_event)
		return RE::BSEventNotifyControl::kContinue;
	if (RE::RaceSexMenu::MENU_NAME == a_event->menuName && !a_event->opening) {
		Register(false);
	}
	return RE::BSEventNotifyControl::kContinue;
}
	
