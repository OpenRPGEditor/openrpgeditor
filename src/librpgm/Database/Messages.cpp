#include "Database/Messages.hpp"
#include "Utils/SignalSlot.hpp"
#include <algorithm>
#include <array>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

void Messages::setText(std::string& current, std::optional<std::string>& original, std::optional<ChangeSignal>& signal, const std::string& value) {
  if (current == value) {
    return;
  }

  const bool notify = !signalsDisabled();
  if (notify && !original) {
    original = current;
  }

  current = value;
  if (notify && signal) {
    emit_signal(*signal, this, value);
  }

  setModified();
}

const std::string& Messages::actionFailure() {
  return m_actionFailure;
}

void Messages::setActionFailure(const std::string& value) {
  setText(m_actionFailure, m_oldactionFailure, m_actionFailureModified, value);
}

const std::string& Messages::actorDamage() {
  return m_actorDamage;
}

void Messages::setActorDamage(const std::string& value) {
  setText(m_actorDamage, m_oldactorDamage, m_actorDamageModified, value);
}

const std::string& Messages::actorDrain() {
  return m_actorDrain;
}

void Messages::setActorDrain(const std::string& value) {
  setText(m_actorDrain, m_oldactorDrain, m_actorDrainModified, value);
}

const std::string& Messages::actorGain() {
  return m_actorGain;
}

void Messages::setActorGain(const std::string& value) {
  setText(m_actorGain, m_oldactorGain, m_actorGainModified, value);
}

const std::string& Messages::actorLoss() {
  return m_actorLoss;
}

void Messages::setActorLoss(const std::string& value) {
  setText(m_actorLoss, m_oldactorLoss, m_actorLossModified, value);
}

const std::string& Messages::actorNoDamage() {
  return m_actorNoDamage;
}

void Messages::setActorNoDamage(const std::string& value) {
  setText(m_actorNoDamage, m_oldactorNoDamage, m_actorNoDamageModified, value);
}

const std::string& Messages::actorNoHit() {
  return m_actorNoHit;
}

void Messages::setActorNoHit(const std::string& value) {
  setText(m_actorNoHit, m_oldactorNoHit, m_actorNoHitModified, value);
}

const std::string& Messages::actorRecovery() {
  return m_actorRecovery;
}

void Messages::setActorRecovery(const std::string& value) {
  setText(m_actorRecovery, m_oldactorRecovery, m_actorRecoveryModified, value);
}

const std::string& Messages::alwaysDash() {
  return m_alwaysDash;
}

void Messages::setAlwaysDash(const std::string& value) {
  setText(m_alwaysDash, m_oldalwaysDash, m_alwaysDashModified, value);
}

const std::string& Messages::bgmVolume() {
  return m_bgmVolume;
}

void Messages::setBgmVolume(const std::string& value) {
  setText(m_bgmVolume, m_oldbgmVolume, m_bgmVolumeModified, value);
}

const std::string& Messages::bgsVolume() {
  return m_bgsVolume;
}

void Messages::setBgsVolume(const std::string& value) {
  setText(m_bgsVolume, m_oldbgsVolume, m_bgsVolumeModified, value);
}

const std::string& Messages::buffAdd() {
  return m_buffAdd;
}

void Messages::setBuffAdd(const std::string& value) {
  setText(m_buffAdd, m_oldbuffAdd, m_buffAddModified, value);
}

const std::string& Messages::buffRemove() {
  return m_buffRemove;
}

void Messages::setBuffRemove(const std::string& value) {
  setText(m_buffRemove, m_oldbuffRemove, m_buffRemoveModified, value);
}

const std::string& Messages::commandRemember() {
  return m_commandRemember;
}

void Messages::setCommandRemember(const std::string& value) {
  setText(m_commandRemember, m_oldcommandRemember, m_commandRememberModified, value);
}

const std::string& Messages::counterAttack() {
  return m_counterAttack;
}

void Messages::setCounterAttack(const std::string& value) {
  setText(m_counterAttack, m_oldcounterAttack, m_counterAttackModified, value);
}

const std::string& Messages::criticalToActor() {
  return m_criticalToActor;
}

void Messages::setCriticalToActor(const std::string& value) {
  setText(m_criticalToActor, m_oldcriticalToActor, m_criticalToActorModified, value);
}

const std::string& Messages::criticalToEnemy() {
  return m_criticalToEnemy;
}

void Messages::setCriticalToEnemy(const std::string& value) {
  setText(m_criticalToEnemy, m_oldcriticalToEnemy, m_criticalToEnemyModified, value);
}

const std::string& Messages::debuffAdd() {
  return m_debuffAdd;
}

void Messages::setDebuffAdd(const std::string& value) {
  setText(m_debuffAdd, m_olddebuffAdd, m_debuffAddModified, value);
}

const std::string& Messages::defeat() {
  return m_defeat;
}

void Messages::setDefeat(const std::string& value) {
  setText(m_defeat, m_olddefeat, m_defeatModified, value);
}

const std::string& Messages::emerge() {
  return m_emerge;
}

void Messages::setEmerge(const std::string& value) {
  setText(m_emerge, m_oldemerge, m_emergeModified, value);
}

const std::string& Messages::enemyDamage() {
  return m_enemyDamage;
}

void Messages::setEnemyDamage(const std::string& value) {
  setText(m_enemyDamage, m_oldenemyDamage, m_enemyDamageModified, value);
}

const std::string& Messages::enemyDrain() {
  return m_enemyDrain;
}

void Messages::setEnemyDrain(const std::string& value) {
  setText(m_enemyDrain, m_oldenemyDrain, m_enemyDrainModified, value);
}

const std::string& Messages::enemyGain() {
  return m_enemyGain;
}

void Messages::setEnemyGain(const std::string& value) {
  setText(m_enemyGain, m_oldenemyGain, m_enemyGainModified, value);
}

const std::string& Messages::enemyLoss() {
  return m_enemyLoss;
}

void Messages::setEnemyLoss(const std::string& value) {
  setText(m_enemyLoss, m_oldenemyLoss, m_enemyLossModified, value);
}

const std::string& Messages::enemyNoDamage() {
  return m_enemyNoDamage;
}

void Messages::setEnemyNoDamage(const std::string& value) {
  setText(m_enemyNoDamage, m_oldenemyNoDamage, m_enemyNoDamageModified, value);
}

const std::string& Messages::enemyNoHit() {
  return m_enemyNoHit;
}

void Messages::setEnemyNoHit(const std::string& value) {
  setText(m_enemyNoHit, m_oldenemyNoHit, m_enemyNoHitModified, value);
}

const std::string& Messages::enemyRecovery() {
  return m_enemyRecovery;
}

void Messages::setEnemyRecovery(const std::string& value) {
  setText(m_enemyRecovery, m_oldenemyRecovery, m_enemyRecoveryModified, value);
}

const std::string& Messages::escapeFailure() {
  return m_escapeFailure;
}

void Messages::setEscapeFailure(const std::string& value) {
  setText(m_escapeFailure, m_oldescapeFailure, m_escapeFailureModified, value);
}

const std::string& Messages::escapeStart() {
  return m_escapeStart;
}

void Messages::setEscapeStart(const std::string& value) {
  setText(m_escapeStart, m_oldescapeStart, m_escapeStartModified, value);
}

const std::string& Messages::evasion() {
  return m_evasion;
}

void Messages::setEvasion(const std::string& value) {
  setText(m_evasion, m_oldevasion, m_evasionModified, value);
}

const std::string& Messages::expNext() {
  return m_expNext;
}

void Messages::setExpNext(const std::string& value) {
  setText(m_expNext, m_oldexpNext, m_expNextModified, value);
}

const std::string& Messages::expTotal() {
  return m_expTotal;
}

void Messages::setExpTotal(const std::string& value) {
  setText(m_expTotal, m_oldexpTotal, m_expTotalModified, value);
}

const std::string& Messages::file() {
  return m_file;
}

void Messages::setFile(const std::string& value) {
  setText(m_file, m_oldfile, m_fileModified, value);
}

const std::string& Messages::levelUp() {
  return m_levelUp;
}

void Messages::setLevelUp(const std::string& value) {
  setText(m_levelUp, m_oldlevelUp, m_levelUpModified, value);
}

const std::string& Messages::loadMessage() {
  return m_loadMessage;
}

void Messages::setLoadMessage(const std::string& value) {
  setText(m_loadMessage, m_oldloadMessage, m_loadMessageModified, value);
}

const std::string& Messages::magicEvasion() {
  return m_magicEvasion;
}

void Messages::setMagicEvasion(const std::string& value) {
  setText(m_magicEvasion, m_oldmagicEvasion, m_magicEvasionModified, value);
}

const std::string& Messages::magicReflection() {
  return m_magicReflection;
}

void Messages::setMagicReflection(const std::string& value) {
  setText(m_magicReflection, m_oldmagicReflection, m_magicReflectionModified, value);
}

const std::string& Messages::meVolume() {
  return m_meVolume;
}

void Messages::setMeVolume(const std::string& value) {
  setText(m_meVolume, m_oldmeVolume, m_meVolumeModified, value);
}

const std::string& Messages::obtainExp() {
  return m_obtainExp;
}

void Messages::setObtainExp(const std::string& value) {
  setText(m_obtainExp, m_oldobtainExp, m_obtainExpModified, value);
}

const std::string& Messages::obtainGold() {
  return m_obtainGold;
}

void Messages::setObtainGold(const std::string& value) {
  setText(m_obtainGold, m_oldobtainGold, m_obtainGoldModified, value);
}

const std::string& Messages::obtainItem() {
  return m_obtainItem;
}

void Messages::setObtainItem(const std::string& value) {
  setText(m_obtainItem, m_oldobtainItem, m_obtainItemModified, value);
}

const std::string& Messages::obtainSkill() {
  return m_obtainSkill;
}

void Messages::setObtainSkill(const std::string& value) {
  setText(m_obtainSkill, m_oldobtainSkill, m_obtainSkillModified, value);
}

const std::string& Messages::partyName() {
  return m_partyName;
}

void Messages::setPartyName(const std::string& value) {
  setText(m_partyName, m_oldpartyName, m_partyNameModified, value);
}

const std::string& Messages::possession() {
  return m_possession;
}

void Messages::setPossession(const std::string& value) {
  setText(m_possession, m_oldpossession, m_possessionModified, value);
}

const std::string& Messages::preemptive() {
  return m_preemptive;
}

void Messages::setPreemptive(const std::string& value) {
  setText(m_preemptive, m_oldpreemptive, m_preemptiveModified, value);
}

const std::string& Messages::saveMessage() {
  return m_saveMessage;
}

void Messages::setSaveMessage(const std::string& value) {
  setText(m_saveMessage, m_oldsaveMessage, m_saveMessageModified, value);
}

const std::string& Messages::seVolume() {
  return m_seVolume;
}

void Messages::setSeVolume(const std::string& value) {
  setText(m_seVolume, m_oldseVolume, m_seVolumeModified, value);
}

const std::string& Messages::substitute() {
  return m_substitute;
}

void Messages::setSubstitute(const std::string& value) {
  setText(m_substitute, m_oldsubstitute, m_substituteModified, value);
}

const std::string& Messages::surprise() {
  return m_surprise;
}

void Messages::setSurprise(const std::string& value) {
  setText(m_surprise, m_oldsurprise, m_surpriseModified, value);
}

const std::string& Messages::useItem() {
  return m_useItem;
}

void Messages::setUseItem(const std::string& value) {
  setText(m_useItem, m_olduseItem, m_useItemModified, value);
}

const std::string& Messages::victory() {
  return m_victory;
}

void Messages::setVictory(const std::string& value) {
  setText(m_victory, m_oldvictory, m_victoryModified, value);
}

const std::string& Messages::autosave() const {
  return m_autosave;
}

void Messages::setAutosave(const std::string& value) {
  setText(m_autosave, m_oldautosave, m_autosaveModified, value);
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::autosaveModified() {
  if (!m_autosaveModified) {
    m_autosaveModified.emplace();
  }

  return *m_autosaveModified;
}

const std::string& Messages::touchUI() const {
  return m_touchUI;
}

void Messages::setTouchUI(const std::string& value) {
  setText(m_touchUI, m_oldtouchUI, m_touchUIModified, value);
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::touchUIModified() {
  if (!m_touchUIModified) {
    m_touchUIModified.emplace();
  }

  return *m_touchUIModified;
}

void Messages::acceptValues() {
  for (const auto& field : fields()) {
    (this->*field.original).reset();
  }
}

void Messages::restoreValues() {
  for (const auto& field : fields()) {
    auto& original = this->*field.original;
    if (original) {
      this->*field.value = std::move(*original);
      original.reset();
    }
  }
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::actionFailureModified() {
  if (!m_actionFailureModified) {
    m_actionFailureModified.emplace();
  }

  return *m_actionFailureModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::actorDamageModified() {
  if (!m_actorDamageModified) {
    m_actorDamageModified.emplace();
  }

  return *m_actorDamageModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::actorDrainModified() {
  if (!m_actorDrainModified) {
    m_actorDrainModified.emplace();
  }

  return *m_actorDrainModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::actorGainModified() {
  if (!m_actorGainModified) {
    m_actorGainModified.emplace();
  }

  return *m_actorGainModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::actorLossModified() {
  if (!m_actorLossModified) {
    m_actorLossModified.emplace();
  }

  return *m_actorLossModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::actorNoDamageModified() {
  if (!m_actorNoDamageModified) {
    m_actorNoDamageModified.emplace();
  }

  return *m_actorNoDamageModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::actorNoHitModified() {
  if (!m_actorNoHitModified) {
    m_actorNoHitModified.emplace();
  }

  return *m_actorNoHitModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::actorRecoveryModified() {
  if (!m_actorRecoveryModified) {
    m_actorRecoveryModified.emplace();
  }

  return *m_actorRecoveryModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::alwaysDashModified() {
  if (!m_alwaysDashModified) {
    m_alwaysDashModified.emplace();
  }

  return *m_alwaysDashModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::bgmVolumeModified() {
  if (!m_bgmVolumeModified) {
    m_bgmVolumeModified.emplace();
  }

  return *m_bgmVolumeModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::bgsVolumeModified() {
  if (!m_bgsVolumeModified) {
    m_bgsVolumeModified.emplace();
  }

  return *m_bgsVolumeModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::buffAddModified() {
  if (!m_buffAddModified) {
    m_buffAddModified.emplace();
  }

  return *m_buffAddModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::buffRemoveModified() {
  if (!m_buffRemoveModified) {
    m_buffRemoveModified.emplace();
  }

  return *m_buffRemoveModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::commandRememberModified() {
  if (!m_commandRememberModified) {
    m_commandRememberModified.emplace();
  }

  return *m_commandRememberModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::counterAttackModified() {
  if (!m_counterAttackModified) {
    m_counterAttackModified.emplace();
  }

  return *m_counterAttackModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::criticalToActorModified() {
  if (!m_criticalToActorModified) {
    m_criticalToActorModified.emplace();
  }

  return *m_criticalToActorModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::criticalToEnemyModified() {
  if (!m_criticalToEnemyModified) {
    m_criticalToEnemyModified.emplace();
  }

  return *m_criticalToEnemyModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::debuffAddModified() {
  if (!m_debuffAddModified) {
    m_debuffAddModified.emplace();
  }

  return *m_debuffAddModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::defeatModified() {
  if (!m_defeatModified) {
    m_defeatModified.emplace();
  }

  return *m_defeatModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::emergeModified() {
  if (!m_emergeModified) {
    m_emergeModified.emplace();
  }

  return *m_emergeModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::enemyDamageModified() {
  if (!m_enemyDamageModified) {
    m_enemyDamageModified.emplace();
  }

  return *m_enemyDamageModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::enemyDrainModified() {
  if (!m_enemyDrainModified) {
    m_enemyDrainModified.emplace();
  }

  return *m_enemyDrainModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::enemyGainModified() {
  if (!m_enemyGainModified) {
    m_enemyGainModified.emplace();
  }

  return *m_enemyGainModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::enemyLossModified() {
  if (!m_enemyLossModified) {
    m_enemyLossModified.emplace();
  }

  return *m_enemyLossModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::enemyNoDamageModified() {
  if (!m_enemyNoDamageModified) {
    m_enemyNoDamageModified.emplace();
  }

  return *m_enemyNoDamageModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::enemyNoHitModified() {
  if (!m_enemyNoHitModified) {
    m_enemyNoHitModified.emplace();
  }

  return *m_enemyNoHitModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::enemyRecoveryModified() {
  if (!m_enemyRecoveryModified) {
    m_enemyRecoveryModified.emplace();
  }

  return *m_enemyRecoveryModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::escapeFailureModified() {
  if (!m_escapeFailureModified) {
    m_escapeFailureModified.emplace();
  }

  return *m_escapeFailureModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::escapeStartModified() {
  if (!m_escapeStartModified) {
    m_escapeStartModified.emplace();
  }

  return *m_escapeStartModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::evasionModified() {
  if (!m_evasionModified) {
    m_evasionModified.emplace();
  }

  return *m_evasionModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::expNextModified() {
  if (!m_expNextModified) {
    m_expNextModified.emplace();
  }

  return *m_expNextModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::expTotalModified() {
  if (!m_expTotalModified) {
    m_expTotalModified.emplace();
  }

  return *m_expTotalModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::fileModified() {
  if (!m_fileModified) {
    m_fileModified.emplace();
  }

  return *m_fileModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::levelUpModified() {
  if (!m_levelUpModified) {
    m_levelUpModified.emplace();
  }

  return *m_levelUpModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::loadMessageModified() {
  if (!m_loadMessageModified) {
    m_loadMessageModified.emplace();
  }

  return *m_loadMessageModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::magicEvasionModified() {
  if (!m_magicEvasionModified) {
    m_magicEvasionModified.emplace();
  }

  return *m_magicEvasionModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::magicReflectionModified() {
  if (!m_magicReflectionModified) {
    m_magicReflectionModified.emplace();
  }

  return *m_magicReflectionModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::meVolumeModified() {
  if (!m_meVolumeModified) {
    m_meVolumeModified.emplace();
  }

  return *m_meVolumeModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::obtainExpModified() {
  if (!m_obtainExpModified) {
    m_obtainExpModified.emplace();
  }

  return *m_obtainExpModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::obtainGoldModified() {
  if (!m_obtainGoldModified) {
    m_obtainGoldModified.emplace();
  }

  return *m_obtainGoldModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::obtainItemModified() {
  if (!m_obtainItemModified) {
    m_obtainItemModified.emplace();
  }

  return *m_obtainItemModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::obtainSkillModified() {
  if (!m_obtainSkillModified) {
    m_obtainSkillModified.emplace();
  }

  return *m_obtainSkillModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::partyNameModified() {
  if (!m_partyNameModified) {
    m_partyNameModified.emplace();
  }

  return *m_partyNameModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::possessionModified() {
  if (!m_possessionModified) {
    m_possessionModified.emplace();
  }

  return *m_possessionModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::preemptiveModified() {
  if (!m_preemptiveModified) {
    m_preemptiveModified.emplace();
  }

  return *m_preemptiveModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::saveMessageModified() {
  if (!m_saveMessageModified) {
    m_saveMessageModified.emplace();
  }

  return *m_saveMessageModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::seVolumeModified() {
  if (!m_seVolumeModified) {
    m_seVolumeModified.emplace();
  }

  return *m_seVolumeModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::substituteModified() {
  if (!m_substituteModified) {
    m_substituteModified.emplace();
  }

  return *m_substituteModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::surpriseModified() {
  if (!m_surpriseModified) {
    m_surpriseModified.emplace();
  }

  return *m_surpriseModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::useItemModified() {
  if (!m_useItemModified) {
    m_useItemModified.emplace();
  }

  return *m_useItemModified;
}

rpgmutils::signal<void(Messages*, const std::string&)>& Messages::victoryModified() {
  if (!m_victoryModified) {
    m_victoryModified.emplace();
  }

  return *m_victoryModified;
}

std::span<const Messages::Field> Messages::fields() {
  static constexpr std::array messageFields{
      Field{.key = "actionFailure", .value = &Messages::m_actionFailure, .original = &Messages::m_oldactionFailure},
      Field{.key = "actorDamage", .value = &Messages::m_actorDamage, .original = &Messages::m_oldactorDamage},
      Field{.key = "actorDrain", .value = &Messages::m_actorDrain, .original = &Messages::m_oldactorDrain},
      Field{.key = "actorGain", .value = &Messages::m_actorGain, .original = &Messages::m_oldactorGain},
      Field{.key = "actorLoss", .value = &Messages::m_actorLoss, .original = &Messages::m_oldactorLoss},
      Field{.key = "actorNoDamage", .value = &Messages::m_actorNoDamage, .original = &Messages::m_oldactorNoDamage},
      Field{.key = "actorNoHit", .value = &Messages::m_actorNoHit, .original = &Messages::m_oldactorNoHit},
      Field{.key = "actorRecovery", .value = &Messages::m_actorRecovery, .original = &Messages::m_oldactorRecovery},
      Field{.key = "alwaysDash", .value = &Messages::m_alwaysDash, .original = &Messages::m_oldalwaysDash},
      Field{.key = "bgmVolume", .value = &Messages::m_bgmVolume, .original = &Messages::m_oldbgmVolume},
      Field{.key = "bgsVolume", .value = &Messages::m_bgsVolume, .original = &Messages::m_oldbgsVolume},
      Field{.key = "buffAdd", .value = &Messages::m_buffAdd, .original = &Messages::m_oldbuffAdd},
      Field{.key = "buffRemove", .value = &Messages::m_buffRemove, .original = &Messages::m_oldbuffRemove},
      Field{.key = "commandRemember", .value = &Messages::m_commandRemember, .original = &Messages::m_oldcommandRemember},
      Field{.key = "counterAttack", .value = &Messages::m_counterAttack, .original = &Messages::m_oldcounterAttack},
      Field{.key = "criticalToActor", .value = &Messages::m_criticalToActor, .original = &Messages::m_oldcriticalToActor},
      Field{.key = "criticalToEnemy", .value = &Messages::m_criticalToEnemy, .original = &Messages::m_oldcriticalToEnemy},
      Field{.key = "debuffAdd", .value = &Messages::m_debuffAdd, .original = &Messages::m_olddebuffAdd},
      Field{.key = "defeat", .value = &Messages::m_defeat, .original = &Messages::m_olddefeat},
      Field{.key = "emerge", .value = &Messages::m_emerge, .original = &Messages::m_oldemerge},
      Field{.key = "enemyDamage", .value = &Messages::m_enemyDamage, .original = &Messages::m_oldenemyDamage},
      Field{.key = "enemyDrain", .value = &Messages::m_enemyDrain, .original = &Messages::m_oldenemyDrain},
      Field{.key = "enemyGain", .value = &Messages::m_enemyGain, .original = &Messages::m_oldenemyGain},
      Field{.key = "enemyLoss", .value = &Messages::m_enemyLoss, .original = &Messages::m_oldenemyLoss},
      Field{.key = "enemyNoDamage", .value = &Messages::m_enemyNoDamage, .original = &Messages::m_oldenemyNoDamage},
      Field{.key = "enemyNoHit", .value = &Messages::m_enemyNoHit, .original = &Messages::m_oldenemyNoHit},
      Field{.key = "enemyRecovery", .value = &Messages::m_enemyRecovery, .original = &Messages::m_oldenemyRecovery},
      Field{.key = "escapeFailure", .value = &Messages::m_escapeFailure, .original = &Messages::m_oldescapeFailure},
      Field{.key = "escapeStart", .value = &Messages::m_escapeStart, .original = &Messages::m_oldescapeStart},
      Field{.key = "evasion", .value = &Messages::m_evasion, .original = &Messages::m_oldevasion},
      Field{.key = "expNext", .value = &Messages::m_expNext, .original = &Messages::m_oldexpNext},
      Field{.key = "expTotal", .value = &Messages::m_expTotal, .original = &Messages::m_oldexpTotal},
      Field{.key = "file", .value = &Messages::m_file, .original = &Messages::m_oldfile},
      Field{.key = "levelUp", .value = &Messages::m_levelUp, .original = &Messages::m_oldlevelUp},
      Field{.key = "loadMessage", .value = &Messages::m_loadMessage, .original = &Messages::m_oldloadMessage},
      Field{.key = "magicEvasion", .value = &Messages::m_magicEvasion, .original = &Messages::m_oldmagicEvasion},
      Field{.key = "magicReflection", .value = &Messages::m_magicReflection, .original = &Messages::m_oldmagicReflection},
      Field{.key = "meVolume", .value = &Messages::m_meVolume, .original = &Messages::m_oldmeVolume},
      Field{.key = "obtainExp", .value = &Messages::m_obtainExp, .original = &Messages::m_oldobtainExp},
      Field{.key = "obtainGold", .value = &Messages::m_obtainGold, .original = &Messages::m_oldobtainGold},
      Field{.key = "obtainItem", .value = &Messages::m_obtainItem, .original = &Messages::m_oldobtainItem},
      Field{.key = "obtainSkill", .value = &Messages::m_obtainSkill, .original = &Messages::m_oldobtainSkill},
      Field{.key = "partyName", .value = &Messages::m_partyName, .original = &Messages::m_oldpartyName},
      Field{.key = "possession", .value = &Messages::m_possession, .original = &Messages::m_oldpossession},
      Field{.key = "preemptive", .value = &Messages::m_preemptive, .original = &Messages::m_oldpreemptive},
      Field{.key = "saveMessage", .value = &Messages::m_saveMessage, .original = &Messages::m_oldsaveMessage},
      Field{.key = "seVolume", .value = &Messages::m_seVolume, .original = &Messages::m_oldseVolume},
      Field{.key = "substitute", .value = &Messages::m_substitute, .original = &Messages::m_oldsubstitute},
      Field{.key = "surprise", .value = &Messages::m_surprise, .original = &Messages::m_oldsurprise},
      Field{.key = "useItem", .value = &Messages::m_useItem, .original = &Messages::m_olduseItem},
      Field{.key = "victory", .value = &Messages::m_victory, .original = &Messages::m_oldvictory},
      Field{.key = "autosave", .value = &Messages::m_autosave, .original = &Messages::m_oldautosave, .mzOnly = true},
      Field{.key = "touchUI", .value = &Messages::m_touchUI, .original = &Messages::m_oldtouchUI, .mzOnly = true},
  };

  return messageFields;
}

void to_json(nlohmann::ordered_json& to, const Messages& messages) {
  to = nlohmann::ordered_json::object();
  if (messages.m_keyOrder) {
    for (const auto& key : *messages.m_keyOrder) {
      to.emplace(key, nullptr);
    }
  }

  for (const auto& [key, value] : messages.m_extensions.items()) {
    to.at(key) = value;
  }

  for (const auto& field : Messages::fields()) {
    const auto& text = messages.*field.value;
    const bool present = messages.m_keyOrder ? to.contains(field.key) : !field.mzOnly;
    if (!text.empty() || (present && !messages.m_extensions.contains(field.key))) {
      if (const auto item = to.find(field.key); item != to.end()) {
        *item = text;
      } else {
        to.emplace(field.key, text);
      }
    }
  }
}

void from_json(const nlohmann::ordered_json& from, Messages& messages) {
  if (!from.is_object()) {
    return;
  }

  const auto fields = Messages::fields();
  for (const auto& field : fields) {
    (messages.*field.value).clear();
  }

  auto& order = messages.m_keyOrder.emplace();
  order.reserve(from.size());
  messages.m_extensions = nullptr;
  for (const auto& [key, value] : from.items()) {
    order.push_back(key);
    const auto field = std::ranges::find(fields, std::string_view(key), &Messages::Field::key);
    if (field != fields.end() && value.is_string()) {
      messages.*field->value = value.get<std::string>();
    } else {
      messages.m_extensions.emplace(key, nlohmann::ordered_json(value));
    }
  }
}
