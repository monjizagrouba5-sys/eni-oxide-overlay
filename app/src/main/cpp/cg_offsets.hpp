
// ================================================================================
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// Telegram Bot: t.me/imguisource_bot
// ImGui Source: t.me/ImGui_Source_FIXNEY
// shit src 🧨: t.me/il2cpp_src
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// ================================================================================

// Chicken Gun 6.0.31 (Unity 6000.3.25f1, IL2CPP arm64-v8a) offsets.
// Values are RVA (file-relative virtual addresses) inside libil2cpp.so.
#pragma once

#include <cstdint>

namespace cg {

// ---- IL2CPP runtime helpers ----
constexpr uint32_t FN_InitMetadata        = 0x218367C; // il2cpp_codegen_initialize_runtime_metadata(void** slot)
constexpr uint32_t FN_InitClass           = 0x21837F8; // il2cpp_codegen_runtime_class_init(Il2CppClass*)
constexpr uint32_t FN_WriteBarrier        = 0x2183628; // il2cpp_gc_wbarrier_set_field
constexpr uint32_t FN_GCThrow             = 0x2183924;

// ---- static singleton metadata slots (.got words pointing at .data metadata usage) ----
constexpr uint32_t SLOT_GameController    = 0x4F2B440; // static instance at static_fields+0x00
constexpr uint32_t SLOT_FPSCamera         = 0x4F2B970; // static instance FPSCamera.instance at static_fields+0
constexpr uint32_t SLOT_GameInputController = 0x4F2D4B8; // static instance at static_fields+0
constexpr uint32_t SLOT_GlobalBulletsPool = 0x4F2B9A0;

// ---- GameInputController ----
constexpr uint32_t FN_GIC_UpdateMouseDeltaMove = 0x246D7E8;
constexpr uint32_t FN_GIC_StopAll              = 0x246996C;

// ---- FPSCamera ----
constexpr uint32_t FN_FPSCam_UpdateBulletPoint = 0x2436398;
constexpr uint32_t FN_FPSCam_get_cam           = 0x24310D8;
constexpr uint32_t FN_FPSCam_get_ourPlayer     = 0x24355BC;

// ---- CharacterMotor ----
constexpr uint32_t FN_CM_ApplyDamage    = 0x235DBFC;
constexpr uint32_t FN_CM_DamageRPC      = 0x235E4DC;
constexpr uint32_t FN_CM_UpdateHP_R     = 0x235EDF0;
constexpr uint32_t FN_CM_UpdateHP_CF    = 0x235F3B4;
constexpr uint32_t FN_CM_UpdateHP_PB    = 0x235F3FC;
constexpr uint32_t FN_CM_UpdateHP_BR    = 0x235F444;
constexpr uint32_t FN_CM_Respawn        = 0x2358638;
constexpr uint32_t FN_CM_GoToSpawnPoint = 0x2361B24;
constexpr uint32_t FN_CM_get_HP         = 0x236279C;
constexpr uint32_t FN_GC_IsTeamMate     = 0x246AE58; // bool IsTeamMate(TeamID teamId)

// ---- Extra methods ----
constexpr uint32_t FN_Time_setTimeScale = 0x4932C64;

// ---- BaseWeaponScript ----
constexpr uint32_t FN_Weapon_PushBullet   = 0x2392D18;
constexpr uint32_t FN_Weapon_Reload       = 0x2392F30;
constexpr uint32_t FN_Weapon_CreateBullet = 0x239312C;
constexpr uint32_t FN_Weapon_get_ammo     = 0x2392A74;
constexpr uint32_t FN_Weapon_set_ammo     = 0x2392A7C;

// ---- DamageReciver2 ----
constexpr uint32_t FN_DamageReciver2_Damage = 0x2364630;

// ---- PlayerWeaponManager ----
constexpr uint32_t FN_PWM_AddWeapon          = 0x237B6A4;
constexpr uint32_t FN_PWM_SelectHandsOnlyGun = 0x237BB2C;
constexpr uint32_t FN_PWM_SelectWeaponStr    = 0x237B1E8;
constexpr uint32_t FN_PWM_SelectWeaponInt    = 0x237BBB4;
constexpr uint32_t FN_PWM_get_gunPrefabsdata = 0x237BB60;

// ---- BasePreviewPrefabItem (weapon definitions) ----
constexpr uint32_t FN_BasePreview_get_id = 0x2303A00;

// ---- UnityEngine core ----
constexpr uint32_t FN_Transform_get_position = 0x49361F4;
constexpr uint32_t FN_Transform_set_position = 0x4936350;
constexpr uint32_t FN_Transform_get_rotation = 0x4936614;
constexpr uint32_t FN_Transform_set_rotation = 0x49366F8;
constexpr uint32_t FN_Transform_get_forward  = 0x4936AD4;
constexpr uint32_t FN_Transform_TransformPoint = 0x4937EC4;
constexpr uint32_t FN_Quaternion_LookRotation  = 0x4917020; // LookRotation(Vector3 forward, Vector3 upwards)
constexpr uint32_t FN_Camera_get_main          = 0x48DB684;
constexpr uint32_t FN_Camera_WorldToScreenPoint = 0x48DB304;
constexpr uint32_t FN_Camera_get_fieldOfView   = 0x48D8280;
constexpr uint32_t FN_Camera_set_fieldOfView   = 0x48D8334;
constexpr uint32_t FN_Screen_get_width         = 0x48E71E4;
constexpr uint32_t FN_Screen_get_height        = 0x48E720C;
constexpr uint32_t FN_Input_get_touchCount     = 0x49A8890;
constexpr uint32_t FN_Input_GetTouch           = 0x49A7BF8;
constexpr uint32_t FN_Object_op_Implicit       = 0x492CFAC; // static bool op_Implicit(Object exists)
constexpr uint32_t FN_Object_get_name          = 0x492D034;
constexpr uint32_t FN_Component_get_transform  = 0x4923AEC;
constexpr uint32_t FN_Component_get_gameObject = 0x4923BBC;
constexpr uint32_t FN_GameObject_get_activeInHierarchy = 0x49274CC;
constexpr uint32_t FN_Behaviour_get_enabled    = 0x492322C;
constexpr uint32_t FN_Behaviour_set_enabled    = 0x49232E0;
constexpr uint32_t FN_EventSystem_get_current  = 0x4C67060;
constexpr uint32_t FN_CharacterController_get_height = 0x49BC394;
constexpr uint32_t FN_Time_get_time            = 0x4932A6C;
constexpr uint32_t FN_Time_get_deltaTime       = 0x4932B3C;

// ---- C# field offsets ----
// GameController (size 0xB0)
constexpr uint32_t GC_Players            = 0x20; // List<CharacterMotor>
constexpr uint32_t GC_OurPlayer          = 0x28; // CharacterMotor
constexpr uint32_t GC_cameraMode         = 0x48;
constexpr uint32_t GC_allCharacterMotors = 0x88;
// CharacterMotor (size 0x2E0)
constexpr uint32_t CM_moveNormalDir      = 0x30;
constexpr uint32_t CM_vertVelocity       = 0x38;
constexpr uint32_t CM_Gravity            = 0x48;
constexpr uint32_t CM_SpeedValue         = 0x4C;
constexpr uint32_t CM_currentSpeed       = 0x50;
constexpr uint32_t CM_JumpSpeed          = 0x54;
constexpr uint32_t CM_characterController = 0x40;
constexpr uint32_t CM_playerInfo         = 0xB0;
constexpr uint32_t CM_playerWeaponManager = 0xB8;
constexpr uint32_t CM_myTeam             = 0xF4;
constexpr uint32_t CM_isNowShooting      = 0x108;
constexpr uint32_t CM_lastShootTime      = 0x22C;
constexpr uint32_t CM_damageReciver      = 0x2D8;
// CharacterMotor.isMine via PhotonView (obtained via GetComponent<PhotonView> 0x3EE10C0)
constexpr uint32_t FN_CM_GetPhotonView   = 0x3EE10C0;
constexpr uint32_t PV_IsMine             = 0x68;
constexpr uint32_t PV_ViewID             = 0x94;
// PlayerInfo (size 0x38)
constexpr uint32_t PI_id                 = 0x10;
constexpr uint32_t PI_name               = 0x18;
constexpr uint32_t PI_hitPoints          = 0x20; // int16
constexpr uint32_t PI_armor              = 0x22; // int16
constexpr uint32_t PI_max_hp             = 0x24; // uint8
constexpr uint32_t PI_max_armor          = 0x25; // uint8
// PlayerWeaponManager (size 0xC0)
constexpr uint32_t PWM_myPlayer          = 0x28;
constexpr uint32_t PWM_CurrentWeapon     = 0x30;
constexpr uint32_t PWM_CurrentWeaponIndex = 0x38;
constexpr uint32_t PWM_bulletTargetPoint = 0x48;
constexpr uint32_t PWM_grenadesCount     = 0x60;
constexpr uint32_t PWM_smokeCount        = 0x64;
constexpr uint32_t PWM_molotovCount      = 0x68;
constexpr uint32_t PWM_MAX_GRENADES      = 0x6C;
constexpr uint32_t PWM_MAX_SMOKE         = 0x70;
constexpr uint32_t PWM_MAX_MOLOTOV       = 0x74;
// BaseWeaponScript (size 0x150)
constexpr uint32_t WPN_gunId              = 0x30;
constexpr uint32_t WPN_bulletType         = 0x38;
constexpr uint32_t WPN_bulletPivots       = 0x50; // Transform[]
constexpr uint32_t WPN_parentPhotonView   = 0x68;
constexpr uint32_t WPN_shootDuration      = 0x70;
constexpr uint32_t WPN_autoshootAimDelay  = 0x74;
constexpr uint32_t WPN_MAX_AMMO           = 0x78;
constexpr uint32_t WPN_ammo               = 0x7C;
constexpr uint32_t WPN_isShooting         = 0xA9;
constexpr uint32_t WPN_isReloading        = 0x114;
constexpr uint32_t WPN_shootedBulletsCount = 0x110;
constexpr uint32_t WPN_gunInfo             = 0x100;
// GunInfo
constexpr uint32_t GUNINFO_errorDelta      = 0x38; // Vector3 spread
// FPSCamera
constexpr uint32_t FPC_normalFOV           = 0x60;
constexpr uint32_t FPC_sniperFOV           = 0x64;
// PlayerGunPrefabData / BasePreviewPrefabItem
constexpr uint32_t GPD_title              = 0x18; // string
// DamageReciver2
constexpr uint32_t DR_dmgPeriod           = 0x20;
constexpr uint32_t DR_target              = 0x28;
constexpr uint32_t DR_targetPhotonView    = 0x30;
// GameInputController (size 0x108)
constexpr uint32_t GIC_mouseDelta         = 0x28;
constexpr uint32_t GIC_joystickDelta      = 0x40;
constexpr uint32_t GIC_moveOffset         = 0x70;
constexpr uint32_t GIC_baseMoveOffset     = 0x78;
constexpr uint32_t GIC_isMousePressed     = 0xD0;
// PhotonView
constexpr uint32_t PV_isMine              = 0x68;

// ---- Il2CppArray / List ----
constexpr uint32_t ARRAY_max_length       = 0x18;
constexpr uint32_t ARRAY_items            = 0x20;
constexpr uint32_t LIST_items             = 0x10; // Il2CppArray*
constexpr uint32_t LIST_size              = 0x18;
// Il2CppString
constexpr uint32_t STR_length             = 0x10;
constexpr uint32_t STR_chars              = 0x14;

} // namespace cg
