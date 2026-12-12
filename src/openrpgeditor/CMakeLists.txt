# include(${PROJECT_SOURCE_DIR}/cmake/StaticAnalyzers.cmake)

configure_file(Editor/App/ProjectInfo.cpp.in Editor/App/ProjectInfo.cpp @ONLY)

add_subdirectory(Math)

#add_library(CommonUI INTERFACE #STATIC
#        Core/CommonUI/IWidget.hpp
#)

#target_include_directories(
#        CommonUI
#        PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
##        ${clip_SOURCE_DIR}
#        ${athena_SOURCE_DIR}/include
#        ${cpuid_SOURCE_DIR}
#        ${CMAKE_SOURCE_DIR}/extern/angelscript/angelscript/include
#        ${CMAKE_SOURCE_DIR}/extern/inih
#        ${CMAKE_SOURCE_DIR}/extern/angelscript/add_on
#)
#target_compile_features(CommonUI PRIVATE cxx_std_23)
#target_link_libraries(
#        CommonUI
#        PUBLIC fmt::fmt-header-only
#        spdlog::spdlog
#        SDL3::SDL3
#        SDL3_image::SDL3_image
#        imgui
#        magic_enum
#        nlohmann_json::nlohmann_json
#        librpgm
#        freetype
#        clip
#        SDL3_mixer::SDL3_mixer
#        oremath
#        libcurl
#        cpuid
#        angelscript
#        angelscript_addons
#        athena-core
#        lcf
#        inih
#)

add_library(
        orecore STATIC
        Editor/App/Application.cpp
        Editor/App/Application.hpp
        Editor/Database/ActionsEditor.cpp
        Editor/Database/ActionsEditor.hpp
        Editor/Widgets/CharacterPicker.cpp
        Editor/Widgets/CharacterPicker.hpp
        Editor/Widgets/ColorFlashPicker.cpp
        Editor/Widgets/ColorFlashPicker.hpp
        Editor/Widgets/ColorTonePicker.cpp
        Editor/Widgets/ColorTonePicker.hpp
        Editor/Project/CreateNewProjectDialog.cpp
        Editor/Project/CreateNewProjectDialog.hpp
        Editor/Map/NewMapDialog.cpp
        Editor/Map/NewMapDialog.hpp
        Editor/Events/MessagePreview.cpp
        Editor/Events/MovementRoutePreview.cpp
        Editor/Events/MovementRoutePreview.hpp
        Editor/Events/MessagePreview.hpp
        Editor/Dialogs/ModalDialog.cpp
        Editor/Dialogs/ModalDialog.hpp
        Editor/Dialogs/DialogLayout.cpp
        Editor/Dialogs/DialogLayout.hpp
        Editor/Database/EffectsEditor.cpp
        Editor/Database/EffectsEditor.hpp
        Editor/Events/EventCommandDialogs.cpp
        Editor/Events/EventCommandEditor.cpp
        Editor/Events/EventCommandEditor.hpp
        Editor/Database/GameObjectBox.hpp
        Editor/Widgets/GameWindowColorPicker.cpp
        Editor/Widgets/GameWindowColorPicker.hpp
        Editor/Widgets/GridAtlasPicker.cpp
        Editor/Widgets/GridAtlasPicker.hpp
        Editor/Dialogs/IDialogController.cpp
        Editor/Dialogs/IDialogController.hpp
        Editor/Widgets/ImagePicker.cpp
        Editor/Widgets/ImagePicker.hpp
        Editor/Widgets/ObjectPicker.hpp
        Editor/Widgets/ObjectPicker.inl
        Editor/Widgets/TextEditor.hpp
        Editor/Widgets/TextEditor.cpp
        Editor/Map/TilesetTilePicker.cpp
        Editor/Map/TilesetTilePicker.hpp
        Editor/Database/RecordListBox.cpp
        Editor/Database/RecordListBox.hpp
        Editor/Database/TraitsEditor.cpp
        Editor/Database/TraitsEditor.hpp
        Editor/Database/TroopMemberBox.cpp
        Editor/Database/TroopMemberBox.hpp
        Editor/Widgets/VariableSwitchPicker.cpp
        Editor/Widgets/VariableSwitchPicker.hpp
        Editor/Project/Directory.cpp
        Editor/Project/Directory.hpp
        Editor/Widgets/FacePicker.cpp
        Editor/Widgets/FacePicker.hpp
        Editor/Database/DatabaseEditor.cpp
        Editor/Database/DatabaseEditor.hpp
        Editor/Database/DBActorsTab.cpp
        Editor/Database/DBActorsTab.hpp
        Editor/Database/DBAnimationsTab.cpp
        Editor/Database/DBAnimationsTab.hpp
        Editor/Database/DBArmorsTab.cpp
        Editor/Database/DBArmorsTab.hpp
        Editor/Database/DBClassesTab.cpp
        Editor/Database/DBClassesTab.hpp
        Editor/Database/DBCommonEventsTab.cpp
        Editor/Database/DBCommonEventsTab.hpp
        Editor/Database/DBEnemiesTab.cpp
        Editor/Database/DBEnemiesTab.hpp
        Editor/Database/DBGameConstantsTab.cpp
        Editor/Database/DBGameConstantsTab.hpp
        Editor/Database/DBItemsTab.cpp
        Editor/Database/DBItemsTab.hpp
        Editor/Database/DBSkillsTab.cpp
        Editor/Database/DBSkillsTab.hpp
        Editor/Database/DBWidgets.hpp
        Editor/Database/DBStatesTab.cpp
        Editor/Database/DBStatesTab.hpp
        Editor/Database/DBSystemTab.cpp
        Editor/Database/DBSystemTab.hpp
        Editor/Database/DBTemplatesTab.cpp
        Editor/Database/DBTemplatesTab.hpp
        Editor/Database/DBTermsTab.cpp
        Editor/Database/DBTermsTab.hpp
        Editor/Database/DBTilesetsTab.cpp
        Editor/Database/DBTilesetsTab.hpp
        Editor/Database/DBTroopsTab.cpp
        Editor/Database/DBTroopsTab.hpp
        Editor/Database/DBTypesTab.cpp
        Editor/Database/DBTypesTab.hpp
        Editor/Database/DBWeaponsTab.cpp
        Editor/Database/DBWeaponsTab.hpp
        Editor/Events/Commands/Dialog_AbortBattle.cpp
        Editor/Events/Commands/Dialog_AbortBattle.hpp
        Editor/Events/Commands/Dialog_BattleProcessing.cpp
        Editor/Events/Commands/Dialog_BattleProcessing.hpp
        Editor/Events/Commands/Dialog_BreakLoop.cpp
        Editor/Events/Commands/Dialog_BreakLoop.hpp
        Editor/Events/Commands/Dialog_ChangeActorImages.cpp
        Editor/Events/Commands/Dialog_ChangeActorImages.hpp
        Editor/Events/Commands/Dialog_ChangeArmors.cpp
        Editor/Events/Commands/Dialog_ChangeArmors.hpp
        Editor/Events/Commands/Dialog_ChangeBattleBack.cpp
        Editor/Events/Commands/Dialog_ChangeBattleBack.hpp
        Editor/Events/Commands/Dialog_ChangeBattleBGM.cpp
        Editor/Events/Commands/Dialog_ChangeBattleBGM.hpp
        Editor/Events/Commands/Dialog_ChangeClass.cpp
        Editor/Events/Commands/Dialog_ChangeClass.hpp
        Editor/Events/Commands/Dialog_ChangeDefeatME.cpp
        Editor/Events/Commands/Dialog_ChangeDefeatME.hpp
        Editor/Events/Commands/Dialog_ChangeEncounter.cpp
        Editor/Events/Commands/Dialog_ChangeEncounter.hpp
        Editor/Events/Commands/Dialog_ChangeEnemyHP.cpp
        Editor/Events/Commands/Dialog_ChangeEnemyHP.hpp
        Editor/Events/Commands/Dialog_ChangeEnemyMP.cpp
        Editor/Events/Commands/Dialog_ChangeEnemyMP.hpp
        Editor/Events/Commands/Dialog_ChangeEnemyState.cpp
        Editor/Events/Commands/Dialog_ChangeEnemyState.hpp
        Editor/Events/Commands/Dialog_ChangeEnemyTP.cpp
        Editor/Events/Commands/Dialog_ChangeEnemyTP.hpp
        Editor/Events/Commands/Dialog_ChangeEquipment.cpp
        Editor/Events/Commands/Dialog_ChangeEquipment.hpp
        Editor/Events/Commands/Dialog_ChangeEXP.cpp
        Editor/Events/Commands/Dialog_ChangeEXP.hpp
        Editor/Events/Commands/Dialog_ChangeFormationAccess.cpp
        Editor/Events/Commands/Dialog_ChangeFormationAccess.hpp
        Editor/Events/Commands/Dialog_ChangeGold.cpp
        Editor/Events/Commands/Dialog_ChangeGold.hpp
        Editor/Events/Commands/Dialog_ChangeHP.cpp
        Editor/Events/Commands/Dialog_ChangeHP.hpp
        Editor/Events/Commands/Dialog_ChangeItems.cpp
        Editor/Events/Commands/Dialog_ChangeItems.hpp
        Editor/Events/Commands/Dialog_ChangeLevel.cpp
        Editor/Events/Commands/Dialog_ChangeLevel.hpp
        Editor/Events/Commands/Dialog_ChangeMapDisplayName.cpp
        Editor/Events/Commands/Dialog_ChangeMapDisplayName.hpp
        Editor/Events/Commands/Dialog_ChangeMenuAccess.cpp
        Editor/Events/Commands/Dialog_ChangeMenuAccess.hpp
        Editor/Events/Commands/Dialog_ChangeMP.cpp
        Editor/Events/Commands/Dialog_ChangeMP.hpp
        Editor/Events/Commands/Dialog_ChangeName.cpp
        Editor/Events/Commands/Dialog_ChangeName.hpp
        Editor/Events/Commands/Dialog_ChangeNickname.cpp
        Editor/Events/Commands/Dialog_ChangeNickname.hpp
        Editor/Events/Commands/Dialog_ChangeParallax.cpp
        Editor/Events/Commands/Dialog_ChangeParallax.hpp
        Editor/Events/Commands/Dialog_ChangeParameter.cpp
        Editor/Events/Commands/Dialog_ChangeParameter.hpp
        Editor/Events/Commands/Dialog_ChangePartyMember.cpp
        Editor/Events/Commands/Dialog_ChangePartyMember.hpp
        Editor/Events/Commands/Dialog_ChangePlayerFollowers.cpp
        Editor/Events/Commands/Dialog_ChangePlayerFollowers.hpp
        Editor/Events/Commands/Dialog_ChangePluginCommand.cpp
        Editor/Events/Commands/Dialog_ChangePluginCommand.hpp
        Editor/Events/Commands/Dialog_ChangeProfile.cpp
        Editor/Events/Commands/Dialog_ChangeProfile.hpp
        Editor/Events/Commands/Dialog_ChangeSaveAccess.cpp
        Editor/Events/Commands/Dialog_ChangeSaveAccess.hpp
        Editor/Events/Commands/Dialog_ChangeSkill.cpp
        Editor/Events/Commands/Dialog_ChangeSkill.hpp
        Editor/Events/Commands/Dialog_ChangeState.cpp
        Editor/Events/Commands/Dialog_ChangeState.hpp
        Editor/Events/Commands/Dialog_ChangeTileset.cpp
        Editor/Events/Commands/Dialog_ChangeTileset.hpp
        Editor/Events/Commands/Dialog_ChangeTP.cpp
        Editor/Events/Commands/Dialog_ChangeTP.hpp
        Editor/Events/Commands/Dialog_ChangeTransparency.cpp
        Editor/Events/Commands/Dialog_ChangeTransparency.hpp
        Editor/Events/Commands/Dialog_ChangeVehicleBGM.cpp
        Editor/Events/Commands/Dialog_ChangeVehicleBGM.hpp
        Editor/Events/Commands/Dialog_ChangeVehicleImage.cpp
        Editor/Events/Commands/Dialog_ChangeVehicleImage.hpp
        Editor/Events/Commands/Dialog_ChangeVictoryME.cpp
        Editor/Events/Commands/Dialog_ChangeVictoryME.hpp
        Editor/Events/Commands/Dialog_ChangeWeapons.cpp
        Editor/Events/Commands/Dialog_ChangeWeapons.hpp
        Editor/Events/Commands/Dialog_ChangeWindowColor.cpp
        Editor/Events/Commands/Dialog_ChangeWindowColor.hpp
        Editor/Events/Commands/Dialog_Comment.cpp
        Editor/Events/Commands/Dialog_Comment.hpp
        Editor/Events/Commands/Dialog_CommonEvent.cpp
        Editor/Events/Commands/Dialog_CommonEvent.hpp
        Editor/Events/Commands/Dialog_ConditionalBranch.cpp
        Editor/Events/Commands/Dialog_ConditionalBranch.hpp
        Editor/Events/Commands/Dialog_ControlSelfSwitch.cpp
        Editor/Events/Commands/Dialog_ControlSelfSwitch.hpp
        Editor/Events/Commands/Dialog_ControlSwitches.cpp
        Editor/Events/Commands/Dialog_ControlSwitches.hpp
        Editor/Events/Commands/Dialog_ControlVariables.cpp
        Editor/Events/Commands/Dialog_ControlVariables.hpp
        Editor/Events/Commands/Dialog_EnemyAppear.cpp
        Editor/Events/Commands/Dialog_EnemyAppear.hpp
        Editor/Events/Commands/Dialog_EnemyRecoverAll.cpp
        Editor/Events/Commands/Dialog_EnemyRecoverAll.hpp
        Editor/Events/Commands/Dialog_EnemyTransform.cpp
        Editor/Events/Commands/Dialog_EnemyTransform.hpp
        Editor/Events/Commands/Dialog_EraseEvent.cpp
        Editor/Events/Commands/Dialog_EraseEvent.hpp
        Editor/Events/Commands/Dialog_ErasePicture.cpp
        Editor/Events/Commands/Dialog_ErasePicture.hpp
        Editor/Events/Commands/Dialog_ExitEventProcessing.cpp
        Editor/Events/Commands/Dialog_ExitEventProcessing.hpp
        Editor/Events/Commands/Dialog_FadeinScreen.cpp
        Editor/Events/Commands/Dialog_FadeinScreen.hpp
        Editor/Events/Commands/Dialog_FadeoutBGM.cpp
        Editor/Events/Commands/Dialog_FadeoutBGM.hpp
        Editor/Events/Commands/Dialog_FadeoutBGS.cpp
        Editor/Events/Commands/Dialog_FadeoutBGS.hpp
        Editor/Events/Commands/Dialog_FadeoutScreen.cpp
        Editor/Events/Commands/Dialog_FadeoutScreen.hpp
        Editor/Events/Commands/Dialog_FlashScreen.cpp
        Editor/Events/Commands/Dialog_FlashScreen.hpp
        Editor/Events/Commands/Dialog_GameData.cpp
        Editor/Events/Commands/Dialog_GameData.hpp
        Editor/Events/Commands/Dialog_GameOver.cpp
        Editor/Events/Commands/Dialog_GameOver.hpp
        Editor/Events/Commands/Dialog_GatherFollowers.cpp
        Editor/Events/Commands/Dialog_GatherFollowers.hpp
        Editor/Events/Commands/Dialog_GetOnOffVehicle.cpp
        Editor/Events/Commands/Dialog_GetOnOffVehicle.hpp
        Editor/Events/Commands/Dialog_InputNumber.cpp
        Editor/Events/Commands/Dialog_InputNumber.hpp
        Editor/Events/Commands/Dialog_JumpToLabel.cpp
        Editor/Events/Commands/Dialog_JumpToLabel.hpp
        Editor/Events/Commands/Dialog_Label.cpp
        Editor/Events/Commands/Dialog_Label.hpp
        Editor/Events/Commands/Dialog_Loop.cpp
        Editor/Events/Commands/Dialog_Loop.hpp
        Editor/Events/Commands/Dialog_MovePicture.cpp
        Editor/Events/Commands/Dialog_MovePicture.hpp
        Editor/Events/Commands/Dialog_NameInputProcessing.cpp
        Editor/Events/Commands/Dialog_NameInputProcessing.hpp
        Editor/Events/Commands/Dialog_OpenMenuScreen.cpp
        Editor/Events/Commands/Dialog_OpenMenuScreen.hpp
        Editor/Events/Commands/Dialog_OpenSaveScreen.cpp
        Editor/Events/Commands/Dialog_OpenSaveScreen.hpp
        Editor/Events/Commands/Dialog_PlayBGM.cpp
        Editor/Events/Commands/Dialog_PlayBGM.hpp
        Editor/Events/Commands/Dialog_PlayBGS.cpp
        Editor/Events/Commands/Dialog_PlayBGS.hpp
        Editor/Events/Commands/Dialog_PlayME.cpp
        Editor/Events/Commands/Dialog_PlayME.hpp
        Editor/Events/Commands/Dialog_PlayMovie.cpp
        Editor/Events/Commands/Dialog_PlayMovie.hpp
        Editor/Events/Commands/Dialog_PlaySE.cpp
        Editor/Events/Commands/Dialog_PlaySE.hpp
        Editor/Events/Commands/Dialog_RecoverAll.cpp
        Editor/Events/Commands/Dialog_RecoverAll.hpp
        Editor/Events/Commands/Dialog_ReplayBGM.cpp
        Editor/Events/Commands/Dialog_ReplayBGM.hpp
        Editor/Events/Commands/Dialog_ReturnToTitle.cpp
        Editor/Events/Commands/Dialog_ReturnToTitle.hpp
        Editor/Events/Commands/Dialog_RotatePicture.cpp
        Editor/Events/Commands/Dialog_RotatePicture.hpp
        Editor/Events/Commands/Dialog_SaveBGM.cpp
        Editor/Events/Commands/Dialog_SaveBGM.hpp
        Editor/Events/Commands/Dialog_Script.cpp
        Editor/Events/Commands/Dialog_Script.hpp
        Editor/Events/Commands/Dialog_ScrollMap.cpp
        Editor/Events/Commands/Dialog_ScrollMap.hpp
        Editor/Events/Commands/Dialog_SelectItem.cpp
        Editor/Events/Commands/Dialog_SelectItem.hpp
        Editor/Events/Commands/Dialog_SetEventLocation.cpp
        Editor/Events/Commands/Dialog_SetEventLocation.hpp
        Editor/Events/Commands/Dialog_SetMovementRoute.cpp
        Editor/Events/Commands/Dialog_SetMovementRoute.hpp
        Editor/Events/Commands/Dialog_SetVehicleLocation.cpp
        Editor/Events/Commands/Dialog_SetVehicleLocation.hpp
        Editor/Events/Commands/Dialog_SetWeatherEffect.cpp
        Editor/Events/Commands/Dialog_SetWeatherEffect.hpp
        Editor/Events/Commands/Dialog_ShakeScreen.cpp
        Editor/Events/Commands/Dialog_ShakeScreen.hpp
        Editor/Events/Commands/Dialog_ShopProcessing.cpp
        Editor/Events/Commands/Dialog_ShopProcessing.hpp
        Editor/Events/Commands/Dialog_ShopProcessing_Goods.cpp
        Editor/Events/Commands/Dialog_ShopProcessing_Goods.hpp
        Editor/Events/Commands/Dialog_ShowAnimation.cpp
        Editor/Events/Commands/Dialog_ShowAnimation.hpp
        Editor/Events/Commands/Dialog_ShowBalloonIcon.cpp
        Editor/Events/Commands/Dialog_ShowBalloonIcon.hpp
        Editor/Events/Commands/Dialog_ShowBattleAnimation.cpp
        Editor/Events/Commands/Dialog_ShowBattleAnimation.hpp
        Editor/Events/Commands/Dialog_ShowChoice.cpp
        Editor/Events/Commands/Dialog_ShowChoice.hpp
        Editor/Events/Commands/Dialog_ShowPicture.cpp
        Editor/Events/Commands/Dialog_ShowPicture.hpp
        Editor/Events/Commands/Dialog_ShowScrollingText.cpp
        Editor/Events/Commands/Dialog_ShowScrollingText.hpp
        Editor/Events/Commands/Dialog_ShowText.cpp
        Editor/Events/Commands/Dialog_ShowText.hpp
        Editor/Events/Commands/Dialog_StopSE.cpp
        Editor/Events/Commands/Dialog_StopSE.hpp
        Editor/Events/Commands/Dialog_ControlTimer.cpp
        Editor/Events/Commands/Dialog_ControlTimer.hpp
        Editor/Events/Commands/Dialog_TintPicture.cpp
        Editor/Events/Commands/Dialog_TintPicture.hpp
        Editor/Events/Commands/Dialog_TintScreen.cpp
        Editor/Events/Commands/Dialog_TintScreen.hpp
        Editor/Events/Commands/Dialog_TransferPlayer.cpp
        Editor/Events/Commands/Dialog_TransferPlayer.hpp
        Editor/Events/Commands/Dialog_Wait.cpp
        Editor/Events/Commands/Dialog_Wait.hpp
        Editor/Events/Commands/EventCommandDialog.hpp
        Editor/Events/Commands/Groups/DurationGroup.cpp
        Editor/Events/Commands/Groups/DurationGroup.hpp
        Editor/Events/Commands/Groups/LocationGroup.cpp
        Editor/Events/Commands/Groups/LocationGroup.hpp
        Editor/Events/Commands/Groups/OperandGroup.cpp
        Editor/Events/Commands/Groups/OperandGroup.hpp
        Editor/Events/Commands/Groups/OperationGroup.cpp
        Editor/Events/Commands/Groups/OperationGroup.hpp
        Editor/Events/Commands/Groups/PictureBlendGroup.cpp
        Editor/Events/Commands/Groups/PictureBlendGroup.hpp
        Editor/Events/Commands/Groups/PicturePositionGroup.cpp
        Editor/Events/Commands/Groups/PicturePositionGroup.hpp
        Editor/Events/Commands/Groups/PictureZoomGroup.cpp
        Editor/Events/Commands/Groups/PictureZoomGroup.hpp
        Editor/Events/Commands/Groups/TargetActorGroup.cpp
        Editor/Events/Commands/Groups/TargetActorGroup.hpp
        Editor/Events/Commands/IEventDialogController.hpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementChangeBlendMode.cpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementChangeBlendMode.hpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementChangeFrequency.cpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementChangeFrequency.hpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementChangeImage.cpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementChangeImage.hpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementChangeOpacity.cpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementChangeOpacity.hpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementChangeSpeed.cpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementChangeSpeed.hpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementJump.cpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementJump.hpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementScript.cpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementScript.hpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementSwitchOFF.cpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementSwitchOFF.hpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementSwitchON.cpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementSwitchON.hpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementWait.cpp
        Editor/Events/Commands/MovementRoute/Dialog_MovementWait.hpp
        Editor/Events/EventEditor.cpp
        Editor/Events/EventEditor.hpp
        Editor/Events/EVPage.cpp
        Editor/Events/EVPage.hpp
        Editor/Events/EventListView.cpp
        Editor/Events/EventListView.hpp
        Editor/App/FirstBoot/FirstBootWizard.cpp
        Editor/App/FirstBoot/FirstBootWizard.hpp
        Editor/App/FirstBoot/IWizardPage.hpp
        Editor/App/FirstBoot/ProjectLocationPage.cpp
        Editor/App/FirstBoot/ProjectLocationPage.hpp
        Editor/App/FirstBoot/RPGMakerLocationAndVersionPage.cpp
        Editor/App/FirstBoot/RPGMakerLocationAndVersionPage.hpp
        Editor/App/FirstBoot/UISettingsPage.cpp
        Editor/App/FirstBoot/UISettingsPage.hpp
        Editor/App/FirstBoot/WelcomePage.cpp
        Editor/App/FirstBoot/WelcomePage.hpp
        Editor/Graphics/CharacterSheet.cpp
        Editor/Graphics/CharacterSheet.hpp
        Editor/Graphics/CheckerboardTexture.cpp
        Editor/Graphics/CheckerboardTexture.hpp
        Editor/Graphics/CheckeredCompositeTexture.cpp
        Editor/Graphics/CheckeredCompositeTexture.hpp
        Editor/Graphics/ColorTonePreview.cpp
        Editor/Graphics/ColorTonePreview.hpp
        Editor/Graphics/FaceSheet.cpp
        Editor/Graphics/FaceSheet.hpp
        Editor/Graphics/GameWindowBackground.cpp
        Editor/Graphics/GameWindowBackground.hpp
        Editor/Graphics/GpuBuffer.cpp
        Editor/Graphics/GpuBuffer.hpp
        Editor/Graphics/GpuTexture.cpp
        Editor/Graphics/GpuTexture.hpp
        Editor/Graphics/IconSheet.cpp
        Editor/Graphics/IconSheet.hpp
        Editor/Graphics/Image.cpp
        Editor/Graphics/Image.hpp
        Editor/Graphics/image_loader.cpp
        Editor/Graphics/image_loader.h
        Editor/Graphics/Renderer.cpp
        Editor/Graphics/Renderer.hpp
        Editor/Graphics/Shader.cpp
        Editor/Graphics/Shader.hpp
        Editor/Graphics/RenderImage.cpp
        Editor/Graphics/RenderImage.hpp
        Editor/Graphics/Shaders/SpriteShaders.hpp
        Editor/Graphics/SideViewBattlerSheet.cpp
        Editor/Graphics/SideViewBattlerSheet.hpp
        Editor/Graphics/SimpleRect.hpp
        Editor/Graphics/stb_image.h
        Editor/Graphics/Texture.cpp
        Editor/Graphics/Texture.hpp
        Editor/Graphics/ParallaxTexture.cpp
        Editor/Graphics/ParallaxTexture.hpp
        Editor/Widgets/ImGuiExt/DockLayout.cpp
        Editor/Widgets/ImGuiExt/DockLayout.hpp
        Editor/Widgets/ImGuiExt/StatusBar.cpp
        Editor/Widgets/ImGuiExt/StatusBar.hpp
        Editor/Widgets/ImGuiExt/ToolBar.cpp
        Editor/Widgets/ImGuiExt/ToolBar.hpp
        Editor/Widgets/ImGuiExt/ImGuiParsedText.cpp
        Editor/Widgets/ImGuiExt/ImGuiParsedText.hpp
        Editor/Widgets/ImGuiExt/ImGuiUtils.cpp
        Editor/Widgets/ImGuiExt/ImGuiUtils.hpp
        Editor/Widgets/ImGuiExt/Layouts.cpp
        Editor/Widgets/ImGuiExt/Layouts.hpp
        Editor/Widgets/ImGuiExt/TextParser.cpp
        Editor/Widgets/ImGuiExt/TextParser.hpp
        Editor/App/Log.cpp
        Editor/App/Log.hpp
        Editor/Map/MapEditor.cpp
        Editor/Map/MapEditor.hpp
        Editor/Map/MapCursor.cpp
        Editor/Map/MapCursor.hpp
        Editor/Map/GameCharacter.cpp
        Editor/Map/GameCharacter.hpp
        Editor/Map/MapEvent.cpp
        Editor/Map/MapEvent.hpp
        Editor/Map/MapProperties.cpp
        Editor/Map/MapProperties.hpp
        Editor/Map/MapListView.cpp
        Editor/Map/MapListView.hpp
        Editor/App/MainWindow.cpp
        Editor/App/MainWindow.hpp
        Editor/Project/ResourceManager.cpp
        Editor/Project/ResourceManager.hpp
        Editor/App/Resources.hpp
        Editor/App/Settings/SettingsDialog.cpp
        Editor/App/Settings/SettingsDialog.hpp
        Editor/App/Settings/GeneralSettingsTab.cpp
        Editor/App/Settings/GeneralSettingsTab.hpp
        Editor/App/Settings/RPGMakerLocationAndVersionTab.cpp
        Editor/App/Settings/RPGMakerLocationAndVersionTab.hpp
        Editor/App/Settings/ISettingsTab.hpp
        Editor/Project/Sound.cpp
        Editor/Project/Sound.hpp
        Editor/Project/Templates/Dialog/TemplateName.cpp
        Editor/Project/Templates/Dialog/TemplateName.hpp
        Editor/Project/Templates/Dialog/TemplatesEvent.cpp
        Editor/Project/Templates/Dialog/TemplatesEvent.hpp
        Editor/Project/Templates/TemplatesCommand.cpp
        Editor/Project/Templates/TemplatesCommand.hpp
        Editor/Project/Templates/TemplatesEventProperties.cpp
        Editor/Project/Templates/TemplatesEventProperties.hpp
        Editor/Project/Templates/TemplatesTint.cpp
        Editor/Project/Templates/TemplatesTint.hpp
        Editor/Events/Troops/TroopsEVEditor.cpp
        Editor/Events/Troops/TroopsEVEditor.hpp
        Editor/Events/Troops/TroopsEVPage.cpp
        Editor/Events/Troops/TroopsEVPage.hpp
        Editor/Map/Tilemap/ITileView.cpp
        Editor/Map/Tilemap/ITileView.hpp
        Editor/App/Undo/DatabaseUndoCommands.cpp
        Editor/App/Undo/DatabaseUndoCommands.hpp
        Editor/App/Undo/MapUndoCommands.cpp
        Editor/App/Undo/MapUndoCommands.hpp
        Editor/App/Undo/UndoCommand.hpp
        Editor/App/Undo/UndoGroup.cpp
        Editor/App/Undo/UndoGroup.hpp
        Editor/App/Undo/UndoRecord.hpp
        Editor/App/Undo/UndoStack.cpp
        Editor/App/Undo/UndoStack.hpp
        Editor/App/Window.cpp
        Editor/App/Window.hpp
        Editor/Map/Tilemap/TilePalette.cpp
        Editor/Map/Tilemap/TilePalette.hpp
        Editor/Map/Tilemap/TileRenderHelper.cpp
        Editor/Map/Tilemap/TileRenderHelper.hpp
        Editor/Graphics/TileMarker.cpp
        Editor/Graphics/TileMarker.hpp
        Editor/App/Settings/UISettingsTab.cpp
        Editor/App/Settings/UISettingsTab.hpp
        Editor/Scripting/Plugins/EditorPluginManager.cpp
        Editor/Scripting/Plugins/EditorPluginManager.hpp
        Editor/App/DirectoryMonitor.cpp
        Editor/App/DirectoryMonitor.hpp
        Editor/Scripting/ScriptEngine.cpp
        Editor/Scripting/ScriptEngine.hpp
        Editor/Scripting/Plugins/EditorPlugin.cpp
        Editor/Scripting/Plugins/EditorPlugin.hpp
        Editor/Scripting/ByteCodeStream.cpp
        Editor/Scripting/ByteCodeStream.hpp
        Editor/Scripting/Bindings.cpp
        Editor/Scripting/Bindings.hpp
        Editor/Scripting/DatabaseEditorBinding.cpp
        Editor/Scripting/DatabaseEditorBinding.hpp
        Editor/Map/Tilemap/TilemapView.cpp
        Editor/Map/Tilemap/TilemapView.hpp
        Editor/Widgets/SoundPicker.cpp
        Editor/Widgets/SoundPicker.hpp
        Editor/Database/DBDocTab.cpp
        Editor/Database/DBDocTab.hpp
        Editor/Events/EventSearcher.cpp
        Editor/Events/EventSearcher.hpp
        Editor/Events/ReferenceSearch.cpp
        Editor/Events/ReferenceSearch.hpp
        Editor/Database/DBMappingsTab.cpp
        Editor/Database/DBMappingsTab.hpp
        Editor/Events/CommonEventPreviewer.cpp
        Editor/Events/CommonEventPreviewer.hpp
        Editor/Events/Interpreter.cpp
        Editor/Events/Interpreter.hpp
        Editor/Project/Import/LibLCF.cpp
        Editor/Project/Import/LibLCF.hpp
        Editor/Database/DBLocaleTab.cpp
        Editor/Database/DBLocaleTab.hpp

        Editor/Scripting/ImGui/ImGuiMath.cpp
        Editor/Scripting/ImGui/ImGuiMath.hpp
        Editor/Scripting/ImGui/ImGuiCoreOperations.cpp
        Editor/Scripting/ImGui/ImGuiCoreOperations.hpp
        Editor/Project/Import/LCF_Importer.cpp
        Editor/Project/Import/LCF_Importer.hpp
        Editor/Project/Import/LCF_Mapping.cpp
        Editor/Project/Import/LCF_Mapping.hpp
        Editor/Events/Commands/MovementRoute/Dialogue_MovementPlaySE.cpp
        Editor/Events/Commands/MovementRoute/Dialogue_MovementPlaySE.hpp
        Editor/Widgets/GroupBox.cpp
        Editor/Widgets/GroupBox.hpp
        Editor/Widgets/AudioEditor.cpp
        Editor/Widgets/AudioEditor.hpp
        Editor/Map/EventTilePicker.cpp
        Editor/Map/EventTilePicker.hpp
        Editor/App/FirstBoot/ExperimentalWarning.cpp
        Editor/App/FirstBoot/ExperimentalWarning.hpp
        Editor/App/AboutDialog.cpp
        Editor/App/AboutDialog.hpp
        Editor/App/ApplicationTheme.cpp
        Editor/App/ApplicationTheme.hpp

        Editor/App/Managers/DownloadManager.cpp
        Editor/App/Managers/DownloadManager.hpp
        Editor/App/Managers/ApplicationThemeManager.cpp
        Editor/App/Managers/ApplicationThemeManager.hpp
        Editor/App/Managers/MapToolsManager.hpp
        Editor/App/Managers/MapToolsManager.cpp
        Editor/App/Managers/NWJSVersionManager.cpp
        Editor/App/Managers/NWJSVersionManager.hpp
        Editor/App/Managers/SettingsManager.cpp
        Editor/App/Managers/SettingsManager.hpp
        Editor/App/Managers/ArchiveJob.cpp
        Editor/App/Managers/ArchiveJob.hpp
        Editor/App/Managers/ArchiveManager.cpp
        Editor/App/Managers/ArchiveManager.hpp
        Editor/App/Managers/NotificationCenter.cpp
        Editor/App/Managers/NotificationCenter.hpp

        Editor/App/Translator/Translator.cpp
        Editor/App/Translator/Translator.hpp
        Editor/App/Translator/TranslationDocument.cpp
        Editor/App/Translator/TranslationDocument.hpp
        Editor/App/Translator/TranslatorDialog.cpp
        Editor/App/Translator/TranslatorDialog.hpp

        Editor/App/StopWatch.cpp
        Editor/App/StopWatch.hpp
        Editor/App/Process.cpp
        Editor/App/Process.hpp
        Editor/Tools/JSONInspector.cpp
        Editor/Tools/JSONInspector.hpp
)

target_include_directories(
        orecore
        PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
        ${clip_SOURCE_DIR}
        ${athena_SOURCE_DIR}/include
        ${cpuid_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/extern/angelscript/angelscript/include
        ${CMAKE_SOURCE_DIR}/extern/inih
        ${CMAKE_SOURCE_DIR}/extern/angelscript/add_on
        ${libarchive_SOURCE_DIR}/libarchive
        ${treesitter_SOURCE_DIR}/lib/include
        ${treesitter_javascript_SOURCE_DIR}/src
)
target_compile_features(orecore PRIVATE cxx_std_23)
target_link_libraries(
        orecore
        PRIVATE
        spdlog::spdlog_header_only
        PUBLIC
        # CommonUI
        SDL3::SDL3
        SDL3_image::SDL3_image
        SDL3_shadercross::SDL3_shadercross
        imgui
        nlohmann_json::nlohmann_json
        librpgm
        freetype
        clip
        SDL3_mixer::SDL3_mixer
        oremath
        libcurl
        cpuid
        angelscript
        angelscript_addons
        athena-core
        lcf
        inih
        magic_enum
        archive_static
        tree-sitter
        tree-sitter-javascript
)
target_compile_definitions(orecore PUBLIC GETTEXT_DOMAIN="${GETTEXT_DOMAIN}" GETTEXT_OUTPUT_DIR="${GETTEXT_OUTPUT_DIR}" PUBLIC ORE_DISABLE_SCRIPTING=0)
ore_precompile_headers(orecore ${ORE_PCH_EDITOR_HEADERS})

# Play-test game debugger (Game > Game Debugger). It only ever talks to
# play-tests started by the editor and adds nothing to deployed games.
option(ORE_GAME_DEBUGGER "Build the play-test game debugger" ON)
if (ORE_GAME_DEBUGGER)
    add_subdirectory(Editor/Tools/GameDebugger)
    target_compile_definitions(orecore PUBLIC ORE_GAME_DEBUGGER=1)
else ()
    target_compile_definitions(orecore PUBLIC ORE_GAME_DEBUGGER=0)
endif ()

# Define set of OS specific files to include
if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_sources(orecore PRIVATE Platform/Windows/Resources.cpp)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    target_sources(orecore PRIVATE Platform/Mac/Resources.cpp)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(orecore PRIVATE Platform/Linux/Resources.cpp)
endif ()

if (CMAKE_CXX_COMPILER_ID STREQUAL "GCC")
    target_compile_options(orecore PRIVATE -Wno-deprecated-enum-enum-conversion)
elseif (CMAKE_CXX_COMPILER_ID STREQUAL "CLANG")
    target_compile_options(orecore PRIVATE -Wno-deprecated-enum-enum-conversion)
elseif (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(orecore PRIVATE /utf-8)
endif ()

add_executable(${NAME} WIN32 MACOSX_BUNDLE Editor/App/Main.cpp Editor/App/ProjectInfo.cpp
        Editor/App/ProjectInfo.hpp
        Editor/Map/Tools/IMapTool.hpp
        Editor/Map/Tools/PenMapTool.hpp
        Editor/Map/Tools/PenMapTool.cpp)

if (CMAKE_CXX_COMPILER_ID STREQUAL "GCC")
    target_compile_options(${NAME} PRIVATE -Wno-deprecated-enum-enum-conversion)
elseif (CMAKE_CXX_COMPILER_ID STREQUAL "CLANG")
    target_compile_options(${NAME} PRIVATE -Wno-deprecated-enum-enum-conversion)
elseif (CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(${NAME} PRIVATE /utf-8)
endif ()

include(${PROJECT_SOURCE_DIR}/src/openrpgeditor/cmake/AppAssets.cmake)
include(${PROJECT_SOURCE_DIR}/src/openrpgeditor/cmake/Packaging.cmake)

target_include_directories(${NAME} PUBLIC)
target_include_directories(
        ${NAME}
        PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
        ${cpuid_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/extern/inih
        ${CMAKE_SOURCE_DIR}/extern/angelscript/angelscript/include
        ${CMAKE_SOURCE_DIR}/extern/angelscript/add_on
        ${treesitter_SOURCE_DIR}/lib/include
        ${treesitter_javascript_SOURCE_DIR}/src
)

target_compile_features(${NAME} PRIVATE cxx_std_23)
target_link_libraries(
        ${NAME}
        PRIVATE
        spdlog::spdlog_header_only
        PUBLIC
        #       CommonUI
        orecore
        SDL3::SDL3
        SDL3_image::SDL3_image
        imgui
        nlohmann_json::nlohmann_json
        librpgm
        librpgmeventcmds
        librpgmmovementroutecmds
        freetype
        SDL3_mixer::SDL3_mixer
        cpuid
        angelscript
        angelscript_addons
        athena-core
        inih
        cpptrace::cpptrace
        tree-sitter
        tree-sitter-javascript
)

# Needed for shared library builds on windows:  copy cpptrace.dll to the same directory as the
# executable for your_target
if (WIN32)
    add_custom_command(
            TARGET ${NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:cpptrace::cpptrace>
            $<TARGET_FILE_DIR:${NAME}>
    )
endif ()
target_compile_definitions(${NAME} PUBLIC GETTEXT_DOMAIN="${GETTEXT_DOMAIN}" GETTEXT_OUTPUT_DIR="${GETTEXT_OUTPUT_DIR}")

if (CMAKE_BUILD_TYPE STREQUAL "Debug" OR CMAKE_BUILD_TYPE STREQUAL
        "RelWithDebugInfo")
    add_compile_definitions(ZLIB_DEBUG)
endif ()

if (CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    add_compile_definitions(_DEBUG DEBUG)
endif ()

if (WIN32)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS=1 NOMINMAX=1)
endif ()