#pragma once

#include <openvr.h>

namespace stand_in
{
using namespace vr;

struct system : IVRSystem
{
	void GetRecommendedRenderTargetSize( uint32_t *pnWidth, uint32_t *pnHeight ) override
	{}
	HmdMatrix44_t GetProjectionMatrix( EVREye eEye, float fNearZ, float fFarZ ) override
	{ return {}; }
	void GetProjectionRaw( EVREye eEye, float *pfLeft, float *pfRight, float *pfTop, float *pfBottom ) override
	{}
	bool ComputeDistortion( EVREye eEye, float fU, float fV, DistortionCoordinates_t *pDistortionCoordinates ) override
	{ return {}; }
	bool ComputeDistortionSet( EVREye eEye, EVRDistortionChannel eChannel, bool bAsNormalizedDeviceCoordinates, uint32_t nNumCoordinates, const DistortionCoordinate_t *pInput, DistortionCoordinate_t *pOutput ) override
	{ return {}; }
	HmdMatrix34_t GetEyeToHeadTransform( EVREye eEye ) override
	{ return {}; }
	bool GetTimeSinceLastVsync( float *pfSecondsSinceLastVsync, uint64_t *pulFrameCounter ) override
	{ return {}; }
	int32_t GetD3D9AdapterIndex() override
	{ return {}; }
	void GetDXGIOutputInfo( int32_t *pnAdapterIndex ) override
	{}
	void GetOutputDevice( uint64_t *pnDevice, ETextureType textureType, VkInstance_T *pInstance ) override
	{}
	bool IsDisplayOnDesktop() override
	{ return {}; }
	bool SetDisplayVisibility( bool bIsVisibleOnDesktop ) override
	{ return {}; }
	void GetDeviceToAbsoluteTrackingPose( ETrackingUniverseOrigin eOrigin, float fPredictedSecondsToPhotonsFromNow, TrackedDevicePose_t *pTrackedDevicePoseArray, uint32_t unTrackedDevicePoseArrayCount ) override
	{}
	HmdMatrix34_t GetSeatedZeroPoseToStandingAbsoluteTrackingPose() override
	{ return {}; }
	HmdMatrix34_t GetRawZeroPoseToStandingAbsoluteTrackingPose() override
	{ return {}; }
	uint32_t GetSortedTrackedDeviceIndicesOfClass( ETrackedDeviceClass eTrackedDeviceClass, vr::TrackedDeviceIndex_t *punTrackedDeviceIndexArray, uint32_t unTrackedDeviceIndexArrayCount, vr::TrackedDeviceIndex_t unRelativeToTrackedDeviceIndex ) override
	{ return {}; }
	EDeviceActivityLevel GetTrackedDeviceActivityLevel( vr::TrackedDeviceIndex_t unDeviceId ) override
	{ return {}; }
	void ApplyTransform( TrackedDevicePose_t *pOutputPose, const TrackedDevicePose_t *pTrackedDevicePose, const HmdMatrix34_t *pTransform ) override
	{}
	vr::TrackedDeviceIndex_t GetTrackedDeviceIndexForControllerRole( vr::ETrackedControllerRole unDeviceType ) override
	{ return {}; }
	vr::ETrackedControllerRole GetControllerRoleForTrackedDeviceIndex( vr::TrackedDeviceIndex_t unDeviceIndex ) override
	{ return {}; }
	ETrackedDeviceClass GetTrackedDeviceClass( vr::TrackedDeviceIndex_t unDeviceIndex ) override
	{ return {}; }
	bool IsTrackedDeviceConnected( vr::TrackedDeviceIndex_t unDeviceIndex ) override
	{ return {}; }
	bool GetBoolTrackedDeviceProperty( vr::TrackedDeviceIndex_t unDeviceIndex, ETrackedDeviceProperty prop, ETrackedPropertyError *pError ) override
	{ return {}; }
	float GetFloatTrackedDeviceProperty( vr::TrackedDeviceIndex_t unDeviceIndex, ETrackedDeviceProperty prop, ETrackedPropertyError *pError ) override
	{ return {}; }
	int32_t GetInt32TrackedDeviceProperty( vr::TrackedDeviceIndex_t unDeviceIndex, ETrackedDeviceProperty prop, ETrackedPropertyError *pError ) override
	{ return {}; }
	uint64_t GetUint64TrackedDeviceProperty( vr::TrackedDeviceIndex_t unDeviceIndex, ETrackedDeviceProperty prop, ETrackedPropertyError *pError ) override
	{ return {}; }
	HmdMatrix34_t GetMatrix34TrackedDeviceProperty( vr::TrackedDeviceIndex_t unDeviceIndex, ETrackedDeviceProperty prop, ETrackedPropertyError *pError ) override
	{ return {}; }
	uint32_t GetArrayTrackedDeviceProperty( vr::TrackedDeviceIndex_t unDeviceIndex, ETrackedDeviceProperty prop, PropertyTypeTag_t propType, void *pBuffer, uint32_t unBufferSize, ETrackedPropertyError *pError ) override
	{ return {}; }
	uint32_t GetStringTrackedDeviceProperty( vr::TrackedDeviceIndex_t unDeviceIndex, ETrackedDeviceProperty prop, char *pchValue, uint32_t unBufferSize, ETrackedPropertyError *pError ) override
	{ return {}; }
	const char *GetPropErrorNameFromEnum( ETrackedPropertyError error ) override
	{ return {}; }
	bool PollNextEvent( VREvent_t *pEvent, uint32_t uncbVREvent ) override
	{ return {}; }
	bool PollNextEventWithPose( ETrackingUniverseOrigin eOrigin, VREvent_t *pEvent, uint32_t uncbVREvent, vr::TrackedDevicePose_t *pTrackedDevicePose ) override
	{ return {}; }
	bool PollNextEventWithPoseAndOverlays( vr::ETrackingUniverseOrigin eOrigin, VREvent_t *pEvent, uint32_t uncbVREvent, TrackedDevicePose_t *pTrackedDevicePose, VROverlayHandle_t *pulOverlayHandle ) override
	{ return {}; }
	const char *GetEventTypeNameFromEnum( EVREventType eType ) override
	{ return {}; }
	HiddenAreaMesh_t GetHiddenAreaMesh( EVREye eEye, EHiddenAreaMeshType type ) override
	{ return {}; }
	bool GetEyeTrackedFoveationCenter( HmdVector2_t *pNdcLeft, HmdVector2_t *pNdcRight ) override
	{ return {}; }
	bool GetEyeTrackedFoveationCenterForProjection( const HmdMatrix44_t *pProjMat, HmdVector2_t *pNdc ) override
	{ return {}; }
	bool GetControllerState( vr::TrackedDeviceIndex_t unControllerDeviceIndex, vr::VRControllerState_t *pControllerState, uint32_t unControllerStateSize ) override
	{ return {}; }
	bool GetControllerStateWithPose( ETrackingUniverseOrigin eOrigin, vr::TrackedDeviceIndex_t unControllerDeviceIndex, vr::VRControllerState_t *pControllerState, uint32_t unControllerStateSize, TrackedDevicePose_t *pTrackedDevicePose ) override
	{ return {}; }
	void TriggerHapticPulse( vr::TrackedDeviceIndex_t unControllerDeviceIndex, uint32_t unAxisId, unsigned short usDurationMicroSec ) override
	{}
	const char *GetButtonIdNameFromEnum( EVRButtonId eButtonId ) override
	{ return {}; }
	const char *GetControllerAxisTypeNameFromEnum( EVRControllerAxisType eAxisType ) override
	{ return {}; }
	bool IsInputAvailable() override
	{ return {}; }
	bool IsSteamVRDrawingControllers() override
	{ return {}; }
	bool ShouldApplicationPause() override
	{ return {}; }
	bool ShouldApplicationReduceRenderingWork() override
	{ return {}; }
	vr::EVRFirmwareError PerformFirmwareUpdate( vr::TrackedDeviceIndex_t unDeviceIndex ) override
	{ return {}; }
	void AcknowledgeQuit_Exiting() override
	{}
	uint32_t GetAppContainerFilePaths( char *pchBuffer, uint32_t unBufferSize ) override
	{ return {}; }
	const char *GetRuntimeVersion() override
	{ return {}; }
	vr::EVRInitError SetSDKVersion( uint32_t nVersionMajor, uint32_t nVersionMinor, uint32_t nVersionBuild ) override
	{ return {}; }
};

struct applications : IVRApplications
{
	EVRApplicationError AddApplicationManifest( const char *pchApplicationManifestFullPath, bool bTemporary ) override
	{ return {}; }
	EVRApplicationError RemoveApplicationManifest( const char *pchApplicationManifestFullPath ) override
	{ return {}; }
	bool IsApplicationInstalled( const char *pchAppKey ) override
	{ return {}; }
	uint32_t GetApplicationCount() override
	{ return {}; }
	EVRApplicationError GetApplicationKeyByIndex( uint32_t unApplicationIndex, char *pchAppKeyBuffer, uint32_t unAppKeyBufferLen ) override
	{ return {}; }
	EVRApplicationError GetApplicationKeyByProcessId( uint32_t unProcessId, char *pchAppKeyBuffer, uint32_t unAppKeyBufferLen ) override
	{ return {}; }
	EVRApplicationError LaunchApplication( const char *pchAppKey ) override
	{ return {}; }
	EVRApplicationError LaunchTemplateApplication( const char *pchTemplateAppKey, const char *pchNewAppKey, const AppOverrideKeys_t *pKeys, uint32_t unKeys ) override
	{ return {}; }
	vr::EVRApplicationError LaunchApplicationFromMimeType( const char *pchMimeType, const char *pchArgs ) override
	{ return {}; }
	EVRApplicationError LaunchDashboardOverlay( const char *pchAppKey ) override
	{ return {}; }
	bool CancelApplicationLaunch( const char *pchAppKey ) override
	{ return {}; }
	EVRApplicationError IdentifyApplication( uint32_t unProcessId, const char *pchAppKey ) override
	{ return {}; }
	uint32_t GetApplicationProcessId( const char *pchAppKey ) override
	{ return {}; }
	const char *GetApplicationsErrorNameFromEnum( EVRApplicationError error ) override
	{ return {}; }
	uint32_t GetApplicationPropertyString( const char *pchAppKey, EVRApplicationProperty eProperty, char *pchPropertyValueBuffer, uint32_t unPropertyValueBufferLen, EVRApplicationError *peError ) override
	{ return {}; }
	bool GetApplicationPropertyBool( const char *pchAppKey, EVRApplicationProperty eProperty, EVRApplicationError *peError ) override
	{ return {}; }
	uint64_t GetApplicationPropertyUint64( const char *pchAppKey, EVRApplicationProperty eProperty, EVRApplicationError *peError ) override
	{ return {}; }
	EVRApplicationError SetApplicationAutoLaunch( const char *pchAppKey, bool bAutoLaunch ) override
	{ return {}; }
	bool GetApplicationAutoLaunch( const char *pchAppKey ) override
	{ return {}; }
	EVRApplicationError SetDefaultApplicationForMimeType( const char *pchAppKey, const char *pchMimeType ) override
	{ return {}; }
	bool GetDefaultApplicationForMimeType( const char *pchMimeType, char *pchAppKeyBuffer, uint32_t unAppKeyBufferLen ) override
	{ return {}; }
	bool GetApplicationSupportedMimeTypes( const char *pchAppKey, char *pchMimeTypesBuffer, uint32_t unMimeTypesBuffer ) override
	{ return {}; }
	uint32_t GetApplicationsThatSupportMimeType( const char *pchMimeType, char *pchAppKeysThatSupportBuffer, uint32_t unAppKeysThatSupportBuffer ) override
	{ return {}; }
	uint32_t GetApplicationLaunchArguments( uint32_t unHandle, char *pchArgs, uint32_t unArgs ) override
	{ return {}; }
	EVRApplicationError GetStartingApplication( char *pchAppKeyBuffer, uint32_t unAppKeyBufferLen ) override
	{ return {}; }
	EVRSceneApplicationState GetSceneApplicationState() override
	{ return {}; }
	EVRApplicationError PerformApplicationPrelaunchCheck( const char *pchAppKey ) override
	{ return {}; }
	const char *GetSceneApplicationStateNameFromEnum( EVRSceneApplicationState state ) override
	{ return {}; }
	EVRApplicationError LaunchInternalProcess( const char *pchBinaryPath, const char *pchArguments, const char *pchWorkingDirectory ) override
	{ return {}; }
	EVRApplicationError RegisterSubprocess( uint32_t nPid ) override
	{ return {}; }
	uint32_t GetCurrentSceneProcessId() override
	{ return {}; }
};

struct chaperonesetup : IVRChaperoneSetup
{
	bool CommitWorkingCopy( EChaperoneConfigFile configFile ) override
	{ return {}; }
	void RevertWorkingCopy() override
	{}
	bool GetWorkingPlayAreaSize( float *pSizeX, float *pSizeZ ) override
	{ return {}; }
	bool GetWorkingPlayAreaRect( HmdQuad_t *rect ) override
	{ return {}; }
	bool GetWorkingCollisionBoundsInfo( HmdQuad_t *pQuadsBuffer, uint32_t* punQuadsCount ) override
	{ return {}; }
	bool GetLiveCollisionBoundsInfo( HmdQuad_t *pQuadsBuffer, uint32_t* punQuadsCount ) override
	{ return {}; }
	bool GetWorkingSeatedZeroPoseToRawTrackingPose( HmdMatrix34_t *pmatSeatedZeroPoseToRawTrackingPose ) override
	{ return {}; }
	bool GetWorkingStandingZeroPoseToRawTrackingPose( HmdMatrix34_t *pmatStandingZeroPoseToRawTrackingPose ) override
	{ return {}; }
	void SetWorkingPlayAreaSize( float sizeX, float sizeZ ) override
	{}
	void SetWorkingCollisionBoundsInfo( HmdQuad_t *pQuadsBuffer, uint32_t unQuadsCount ) override
	{}
	void SetWorkingPerimeter( const HmdVector2_t *pPointBuffer, uint32_t unPointCount ) override
	{}
	void SetWorkingSeatedZeroPoseToRawTrackingPose( const HmdMatrix34_t *pMatSeatedZeroPoseToRawTrackingPose ) override
	{}
	void SetWorkingStandingZeroPoseToRawTrackingPose( const HmdMatrix34_t *pMatStandingZeroPoseToRawTrackingPose ) override
	{}
	void ReloadFromDisk( EChaperoneConfigFile configFile ) override
	{}
	bool GetLiveSeatedZeroPoseToRawTrackingPose( HmdMatrix34_t *pmatSeatedZeroPoseToRawTrackingPose ) override
	{ return {}; }
	bool ExportLiveToBuffer( char *pBuffer, uint32_t *pnBufferLength ) override
	{ return {}; }
	bool ImportFromBufferToWorking( const char *pBuffer, uint32_t nImportFlags ) override
	{ return {}; }
	void ShowWorkingSetPreview() override
	{}
	void HideWorkingSetPreview() override
	{}
	void RoomSetupStarting() override
	{}
};

struct input : IVRInput
{
	EVRInputError SetActionManifestPath( const char *pchActionManifestPath ) override
	{ return {}; }
	EVRInputError GetActionSetHandle( const char *pchActionSetName, VRActionSetHandle_t *pHandle ) override
	{ return {}; }
	EVRInputError GetActionHandle( const char *pchActionName, VRActionHandle_t *pHandle ) override
	{ return {}; }
	EVRInputError GetInputSourceHandle( const char *pchInputSourcePath, VRInputValueHandle_t *pHandle ) override
	{ return {}; }
	EVRInputError UpdateActionState( VRActiveActionSet_t *pSets, uint32_t unSizeOfVRSelectedActionSet_t, uint32_t unSetCount ) override
	{ return {}; }
	EVRInputError GetDigitalActionData( VRActionHandle_t action, InputDigitalActionData_t *pActionData, uint32_t unActionDataSize, VRInputValueHandle_t ulRestrictToDevice ) override
	{ return {}; }
	EVRInputError GetAnalogActionData( VRActionHandle_t action, InputAnalogActionData_t *pActionData, uint32_t unActionDataSize, VRInputValueHandle_t ulRestrictToDevice ) override
	{ return {}; }
	EVRInputError GetPoseActionDataRelativeToNow( VRActionHandle_t action, ETrackingUniverseOrigin eOrigin, float fPredictedSecondsFromNow, InputPoseActionData_t *pActionData, uint32_t unActionDataSize, VRInputValueHandle_t ulRestrictToDevice ) override
	{ return {}; }
	EVRInputError GetPoseActionDataForNextFrame( VRActionHandle_t action, ETrackingUniverseOrigin eOrigin, InputPoseActionData_t *pActionData, uint32_t unActionDataSize, VRInputValueHandle_t ulRestrictToDevice ) override
	{ return {}; }
	EVRInputError GetSkeletalActionData( VRActionHandle_t action, InputSkeletalActionData_t *pActionData, uint32_t unActionDataSize ) override
	{ return {}; }
	EVRInputError GetDominantHand( ETrackedControllerRole *peDominantHand ) override
	{ return {}; }
	EVRInputError SetDominantHand( ETrackedControllerRole eDominantHand ) override
	{ return {}; }
	EVRInputError GetEyeTrackingDataRelativeToNow( VRActionHandle_t action, vr::ETrackingUniverseOrigin eOrigin, float fPredictedSecondsFromNow, vr::VREyeTrackingData_t *pEyeTrackingData, uint32_t ulEyeTrackingDataSize ) override
	{ return {}; }
	EVRInputError GetEyeTrackingDataForNextFrame( VRActionHandle_t action, vr::ETrackingUniverseOrigin eOrigin, vr::VREyeTrackingData_t *pEyeTrackingData, uint32_t ulEyeTrackingDataSize ) override
	{ return {}; }
	EVRInputError GetBoneCount( VRActionHandle_t action, uint32_t* pBoneCount ) override
	{ return {}; }
	EVRInputError GetBoneHierarchy( VRActionHandle_t action, BoneIndex_t* pParentIndices, uint32_t unIndexArayCount ) override
	{ return {}; }
	EVRInputError GetBoneName( VRActionHandle_t action, BoneIndex_t nBoneIndex, char* pchBoneName, uint32_t unNameBufferSize ) override
	{ return {}; }
	EVRInputError GetSkeletalReferenceTransforms( VRActionHandle_t action, EVRSkeletalTransformSpace eTransformSpace, EVRSkeletalReferencePose eReferencePose, VRBoneTransform_t *pTransformArray, uint32_t unTransformArrayCount ) override
	{ return {}; }
	EVRInputError GetSkeletalTrackingLevel( VRActionHandle_t action, EVRSkeletalTrackingLevel* pSkeletalTrackingLevel ) override
	{ return {}; }
	EVRInputError GetSkeletalBoneData( VRActionHandle_t action, EVRSkeletalTransformSpace eTransformSpace, EVRSkeletalMotionRange eMotionRange, VRBoneTransform_t *pTransformArray, uint32_t unTransformArrayCount ) override
	{ return {}; }
	EVRInputError GetSkeletalSummaryData( VRActionHandle_t action, EVRSummaryType eSummaryType, VRSkeletalSummaryData_t * pSkeletalSummaryData ) override
	{ return {}; }
	EVRInputError GetSkeletalBoneDataCompressed( VRActionHandle_t action, EVRSkeletalMotionRange eMotionRange, void *pvCompressedData, uint32_t unCompressedSize, uint32_t *punRequiredCompressedSize ) override
	{ return {}; }
	EVRInputError DecompressSkeletalBoneData( const void *pvCompressedBuffer, uint32_t unCompressedBufferSize, EVRSkeletalTransformSpace eTransformSpace, VRBoneTransform_t *pTransformArray, uint32_t unTransformArrayCount ) override
	{ return {}; }
	EVRInputError TriggerHapticVibrationAction( VRActionHandle_t action, float fStartSecondsFromNow, float fDurationSeconds, float fFrequency, float fAmplitude, VRInputValueHandle_t ulRestrictToDevice ) override
	{ return {}; }
	EVRInputError GetActionOrigins( VRActionSetHandle_t actionSetHandle, VRActionHandle_t digitalActionHandle, VRInputValueHandle_t *originsOut, uint32_t originOutCount ) override
	{ return {}; }
	EVRInputError GetOriginLocalizedName( VRInputValueHandle_t origin, char *pchNameArray, uint32_t unNameArraySize, int32_t unStringSectionsToInclude ) override
	{ return {}; }
	EVRInputError GetOriginTrackedDeviceInfo( VRInputValueHandle_t origin, InputOriginInfo_t *pOriginInfo, uint32_t unOriginInfoSize ) override
	{ return {}; }
	EVRInputError GetActionBindingInfo( VRActionHandle_t action, InputBindingInfo_t *pOriginInfo, uint32_t unBindingInfoSize, uint32_t unBindingInfoCount, uint32_t *punReturnedBindingInfoCount ) override
	{ return {}; }
	EVRInputError ShowActionOrigins( VRActionSetHandle_t actionSetHandle, VRActionHandle_t ulActionHandle ) override
	{ return {}; }
	EVRInputError ShowBindingsForActionSet( VRActiveActionSet_t *pSets, uint32_t unSizeOfVRSelectedActionSet_t, uint32_t unSetCount, VRInputValueHandle_t originToHighlight ) override
	{ return {}; }
	EVRInputError GetComponentStateForBinding( const char *pchRenderModelName, const char *pchComponentName, const InputBindingInfo_t *pOriginInfo, uint32_t unBindingInfoSize, uint32_t unBindingInfoCount, vr::RenderModel_ComponentState_t *pComponentState ) override
	{ return {}; }
	bool IsUsingLegacyInput() override
	{ return {}; }
	EVRInputError OpenBindingUI( const char* pchAppKey, VRActionSetHandle_t ulActionSetHandle, VRInputValueHandle_t ulDeviceHandle, bool bShowOnDesktop ) override
	{ return {}; }
	EVRInputError GetBindingVariant( vr::VRInputValueHandle_t ulDevicePath, char *pchVariantArray, uint32_t unVariantArraySize ) override
	{ return {}; }
};

}
