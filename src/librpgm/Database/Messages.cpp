#include "Database/Messages.hpp"

const std::string& Messages::actionFailure() {
  return m_actionFailure;
}

void Messages::setActionFailure(const std::string& value) {
  if (m_actionFailure == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(actionFailure);
  if (!signalsDisabled()) {
    emit_signal(actionFailureModified(), this, value);
  }

  setModified();
}

const std::string& Messages::actorDamage() {
  return m_actorDamage;
}

void Messages::setActorDamage(const std::string& value) {
  if (m_actorDamage == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(actorDamage);
  m_actorDamage = value;
  if (!signalsDisabled()) {
    emit_signal(actorDamageModified(), this, value);
  }

  setModified();
}

const std::string& Messages::actorDrain() {
  return m_actorDrain;
}

void Messages::setActorDrain(const std::string& value) {
  if (m_actorDrain == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(actorDrain);
  m_actorDrain = value;
  if (!signalsDisabled()) {
    emit_signal(actorDrainModified(), this, value);
  }

  setModified();
}

const std::string& Messages::actorGain() {
  return m_actorGain;
}

void Messages::setActorGain(const std::string& value) {
  if (m_actorGain == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(actorGain);
  m_actorGain = value;
  if (!signalsDisabled()) {
    emit_signal(actorGainModified(), this, value);
  }

  setModified();
}

const std::string& Messages::actorLoss() {
  return m_actorLoss;
}

void Messages::setActorLoss(const std::string& value) {
  if (m_actorLoss == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(actorLoss);
  m_actorLoss = value;
  if (!signalsDisabled()) {
    emit_signal(actorLossModified(), this, value);
  }

  setModified();
}

const std::string& Messages::actorNoDamage() {
  return m_actorNoDamage;
}

void Messages::setActorNoDamage(const std::string& value) {
  if (m_actorNoDamage == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(actorNoDamage);
  m_actorNoDamage = value;
  if (!signalsDisabled()) {
    emit_signal(actorNoDamageModified(), this, value);
  }

  setModified();
}

const std::string& Messages::actorNoHit() {
  return m_actorNoHit;
}

void Messages::setActorNoHit(const std::string& value) {
  if (m_actorNoHit == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(actorNoHit);
  m_actorNoHit = value;
  if (!signalsDisabled()) {
    emit_signal(actorNoHitModified(), this, value);
  }

  setModified();
}

const std::string& Messages::actorRecovery() {
  return m_actorRecovery;
}

void Messages::setActorRecovery(const std::string& value) {
  if (m_actorRecovery == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(actorRecovery);
  m_actorRecovery = value;
  if (!signalsDisabled()) {
    emit_signal(actorRecoveryModified(), this, value);
  }

  setModified();
}

const std::string& Messages::alwaysDash() {
  return m_alwaysDash;
}

void Messages::setAlwaysDash(const std::string& value) {
  if (m_alwaysDash == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(alwaysDash);
  m_alwaysDash = value;
  if (!signalsDisabled()) {
    emit_signal(alwaysDashModified(), this, value);
  }

  setModified();
}

const std::string& Messages::bgmVolume() {
  return m_bgmVolume;
}

void Messages::setBgmVolume(const std::string& value) {
  if (m_bgmVolume == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(bgmVolume);
  m_bgmVolume = value;
  if (!signalsDisabled()) {
    emit_signal(bgmVolumeModified(), this, value);
  }

  setModified();
}

const std::string& Messages::bgsVolume() {
  return m_bgsVolume;
}

void Messages::setBgsVolume(const std::string& value) {
  if (m_bgsVolume == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(bgsVolume);
  m_bgsVolume = value;
  if (!signalsDisabled()) {
    emit_signal(bgsVolumeModified(), this, value);
  }

  setModified();
}

const std::string& Messages::buffAdd() {
  return m_buffAdd;
}

void Messages::setBuffAdd(const std::string& value) {
  if (m_buffAdd == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(buffAdd);
  m_buffAdd = value;
  if (!signalsDisabled()) {
    emit_signal(buffAddModified(), this, value);
  }

  setModified();
}

const std::string& Messages::buffRemove() {
  return m_buffRemove;
}

void Messages::setBuffRemove(const std::string& value) {
  if (m_buffRemove == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(buffRemove);
  m_buffRemove = value;
  if (!signalsDisabled()) {
    emit_signal(buffRemoveModified(), this, value);
  }

  setModified();
}

const std::string& Messages::commandRemember() {
  return m_commandRemember;
}

void Messages::setCommandRemember(const std::string& value) {
  if (m_commandRemember == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(commandRemember);
  m_commandRemember = value;
  if (!signalsDisabled()) {
    emit_signal(commandRememberModified(), this, value);
  }

  setModified();
}

const std::string& Messages::counterAttack() {
  return m_counterAttack;
}

void Messages::setCounterAttack(const std::string& value) {
  if (m_counterAttack == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(counterAttack);
  m_counterAttack = value;
  if (!signalsDisabled()) {
    emit_signal(counterAttackModified(), this, value);
  }

  setModified();
}

const std::string& Messages::criticalToActor() {
  return m_criticalToActor;
}

void Messages::setCriticalToActor(const std::string& value) {
  if (m_criticalToActor == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(criticalToActor);
  m_criticalToActor = value;
  if (!signalsDisabled()) {
    emit_signal(criticalToActorModified(), this, value);
  }

  setModified();
}

const std::string& Messages::criticalToEnemy() {
  return m_criticalToEnemy;
}

void Messages::setCriticalToEnemy(const std::string& value) {
  if (m_criticalToEnemy == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(criticalToEnemy);
  m_criticalToEnemy = value;
  if (!signalsDisabled()) {
    emit_signal(criticalToEnemyModified(), this, value);
  }

  setModified();
}

const std::string& Messages::debuffAdd() {
  return m_debuffAdd;
}

void Messages::setDebuffAdd(const std::string& value) {
  if (m_debuffAdd == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(debuffAdd);
  m_debuffAdd = value;
  if (!signalsDisabled()) {
    emit_signal(debuffAddModified(), this, value);
  }

  setModified();
}

const std::string& Messages::defeat() {
  return m_defeat;
}

void Messages::setDefeat(const std::string& value) {
  if (m_defeat == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(defeat);
  m_defeat = value;
  if (!signalsDisabled()) {
    emit_signal(defeatModified(), this, value);
  }

  setModified();
}

const std::string& Messages::emerge() {
  return m_emerge;
}

void Messages::setEmerge(const std::string& value) {
  if (m_emerge == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(emerge);
  m_emerge = value;
  if (!signalsDisabled()) {
    emit_signal(emergeModified(), this, value);
  }

  setModified();
}

const std::string& Messages::enemyDamage() {
  return m_enemyDamage;
}

void Messages::setEnemyDamage(const std::string& value) {
  if (m_enemyDamage == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(enemyDamage);
  m_enemyDamage = value;
  if (!signalsDisabled()) {
    emit_signal(enemyDamageModified(), this, value);
  }

  setModified();
}

const std::string& Messages::enemyDrain() {
  return m_enemyDrain;
}

void Messages::setEnemyDrain(const std::string& value) {
  if (m_enemyDrain == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(enemyDrain);
  m_enemyDrain = value;
  if (!signalsDisabled()) {
    emit_signal(enemyDrainModified(), this, value);
  }

  setModified();
}

const std::string& Messages::enemyGain() {
  return m_enemyGain;
}

void Messages::setEnemyGain(const std::string& value) {
  if (m_enemyGain == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(enemyGain);
  m_enemyGain = value;
  if (!signalsDisabled()) {
    emit_signal(enemyGainModified(), this, value);
  }

  setModified();
}

const std::string& Messages::enemyLoss() {
  return m_enemyLoss;
}

void Messages::setEnemyLoss(const std::string& value) {
  if (m_enemyLoss == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(enemyLoss);
  m_enemyLoss = value;
  if (!signalsDisabled()) {
    emit_signal(enemyLossModified(), this, value);
  }

  setModified();
}

const std::string& Messages::enemyNoDamage() {
  return m_enemyNoDamage;
}

void Messages::setEnemyNoDamage(const std::string& value) {
  if (m_enemyNoDamage == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(enemyNoDamage);
  m_enemyNoDamage = value;
  if (!signalsDisabled()) {
    emit_signal(enemyNoDamageModified(), this, value);
  }

  setModified();
}

const std::string& Messages::enemyNoHit() {
  return m_enemyNoHit;
}

void Messages::setEnemyNoHit(const std::string& value) {
  if (m_enemyNoHit == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(enemyNoHit);
  m_enemyNoHit = value;
  if (!signalsDisabled()) {
    emit_signal(enemyNoHitModified(), this, value);
  }

  setModified();
}

const std::string& Messages::enemyRecovery() {
  return m_enemyRecovery;
}

void Messages::setEnemyRecovery(const std::string& value) {
  if (m_enemyRecovery == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(enemyRecovery);
  m_enemyRecovery = value;
  if (!signalsDisabled()) {
    emit_signal(enemyRecoveryModified(), this, value);
  }

  setModified();
}

const std::string& Messages::escapeFailure() {
  return m_escapeFailure;
}

void Messages::setEscapeFailure(const std::string& value) {
  if (m_escapeFailure == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(escapeFailure);
  m_escapeFailure = value;
  if (!signalsDisabled()) {
    emit_signal(escapeFailureModified(), this, value);
  }

  setModified();
}

const std::string& Messages::escapeStart() {
  return m_escapeStart;
}

void Messages::setEscapeStart(const std::string& value) {
  if (m_escapeStart == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(escapeStart);
  m_escapeStart = value;
  if (!signalsDisabled()) {
    emit_signal(escapeStartModified(), this, value);
  }

  setModified();
}

const std::string& Messages::evasion() {
  return m_evasion;
}

void Messages::setEvasion(const std::string& value) {
  if (m_evasion == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(evasion);
  m_evasion = value;
  if (!signalsDisabled()) {
    emit_signal(evasionModified(), this, value);
  }

  setModified();
}

const std::string& Messages::expNext() {
  return m_expNext;
}

void Messages::setExpNext(const std::string& value) {
  if (m_expNext == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(expNext);
  m_expNext = value;
  if (!signalsDisabled()) {
    emit_signal(expNextModified(), this, value);
  }

  setModified();
}

const std::string& Messages::expTotal() {
  return m_expTotal;
}

void Messages::setExpTotal(const std::string& value) {
  if (m_expTotal == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(expTotal);
  m_expTotal = value;
  if (!signalsDisabled()) {
    emit_signal(expTotalModified(), this, value);
  }

  setModified();
}

const std::string& Messages::file() {
  return m_file;
}

void Messages::setFile(const std::string& value) {
  if (m_file == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(file);
  m_file = value;
  if (!signalsDisabled()) {
    emit_signal(fileModified(), this, value);
  }

  setModified();
}

const std::string& Messages::levelUp() {
  return m_levelUp;
}

void Messages::setLevelUp(const std::string& value) {
  if (m_levelUp == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(levelUp);
  m_levelUp = value;
  if (!signalsDisabled()) {
    emit_signal(levelUpModified(), this, value);
  }

  setModified();
}

const std::string& Messages::loadMessage() {
  return m_loadMessage;
}

void Messages::setLoadMessage(const std::string& value) {
  if (m_loadMessage == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(loadMessage);
  m_loadMessage = value;
  if (!signalsDisabled()) {
    emit_signal(loadMessageModified(), this, value);
  }

  setModified();
}

const std::string& Messages::magicEvasion() {
  return m_magicEvasion;
}

void Messages::setMagicEvasion(const std::string& value) {
  if (m_magicEvasion == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(magicEvasion);
  m_magicEvasion = value;
  if (!signalsDisabled()) {
    emit_signal(magicEvasionModified(), this, value);
  }

  setModified();
}

const std::string& Messages::magicReflection() {
  return m_magicReflection;
}

void Messages::setMagicReflection(const std::string& value) {
  if (m_magicReflection == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(magicReflection);
  m_magicReflection = value;
  if (!signalsDisabled()) {
    emit_signal(magicReflectionModified(), this, value);
  }

  setModified();
}

const std::string& Messages::meVolume() {
  return m_meVolume;
}

void Messages::setMeVolume(const std::string& value) {
  if (m_meVolume == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(meVolume);
  m_meVolume = value;
  if (!signalsDisabled()) {
    emit_signal(meVolumeModified(), this, value);
  }

  setModified();
}

const std::string& Messages::obtainExp() {
  return m_obtainExp;
}

void Messages::setObtainExp(const std::string& value) {
  if (m_obtainExp == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(obtainExp);
  m_obtainExp = value;
  if (!signalsDisabled()) {
    emit_signal(obtainExpModified(), this, value);
  }

  setModified();
}

const std::string& Messages::obtainGold() {
  return m_obtainGold;
}

void Messages::setObtainGold(const std::string& value) {
  if (m_obtainGold == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(obtainGold);
  m_obtainGold = value;
  if (!signalsDisabled()) {
    emit_signal(obtainGoldModified(), this, value);
  }

  setModified();
}

const std::string& Messages::obtainItem() {
  return m_obtainItem;
}

void Messages::setObtainItem(const std::string& value) {
  if (m_obtainItem == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(obtainItem);
  m_obtainItem = value;
  if (!signalsDisabled()) {
    emit_signal(obtainItemModified(), this, value);
  }

  setModified();
}

const std::string& Messages::obtainSkill() {
  return m_obtainSkill;
}

void Messages::setObtainSkill(const std::string& value) {
  if (m_obtainSkill == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(obtainSkill);
  m_obtainSkill = value;
  if (!signalsDisabled()) {
    emit_signal(obtainSkillModified(), this, value);
  }

  setModified();
}

const std::string& Messages::partyName() {
  return m_partyName;
}

void Messages::setPartyName(const std::string& value) {
  if (m_partyName == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(partyName);
  m_partyName = value;
  if (!signalsDisabled()) {
    emit_signal(partyNameModified(), this, value);
  }

  setModified();
}

const std::string& Messages::possession() {
  return m_possession;
}

void Messages::setPossession(const std::string& value) {
  if (m_possession == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(possession);
  m_possession = value;
  if (!signalsDisabled()) {
    emit_signal(possessionModified(), this, value);
  }

  setModified();
}

const std::string& Messages::preemptive() {
  return m_preemptive;
}

void Messages::setPreemptive(const std::string& value) {
  if (m_preemptive == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(preemptive);
  m_preemptive = value;
  if (!signalsDisabled()) {
    emit_signal(preemptiveModified(), this, value);
  }

  setModified();
}

const std::string& Messages::saveMessage() {
  return m_saveMessage;
}

void Messages::setSaveMessage(const std::string& value) {
  if (m_saveMessage == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(saveMessage);
  m_saveMessage = value;
  if (!signalsDisabled()) {
    emit_signal(saveMessageModified(), this, value);
  }

  setModified();
}

const std::string& Messages::seVolume() {
  return m_seVolume;
}

void Messages::setSeVolume(const std::string& value) {
  if (m_seVolume == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(seVolume);
  m_seVolume = value;
  if (!signalsDisabled()) {
    emit_signal(seVolumeModified(), this, value);
  }

  setModified();
}

const std::string& Messages::substitute() {
  return m_substitute;
}

void Messages::setSubstitute(const std::string& value) {
  if (m_substitute == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(substitute);
  m_substitute = value;
  if (!signalsDisabled()) {
    emit_signal(substituteModified(), this, value);
  }

  setModified();
}

const std::string& Messages::surprise() {
  return m_surprise;
}

void Messages::setSurprise(const std::string& value) {
  if (m_surprise == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(surprise);
  m_surprise = value;
  if (!signalsDisabled()) {
    emit_signal(surpriseModified(), this, value);
  }

  setModified();
}

const std::string& Messages::useItem() {
  return m_useItem;
}

void Messages::setUseItem(const std::string& value) {
  if (m_useItem == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(useItem);
  m_useItem = value;
  if (!signalsDisabled()) {
    emit_signal(useItemModified(), this, value);
  }

  setModified();
}

const std::string& Messages::victory() {
  return m_victory;
}

void Messages::setVictory(const std::string& value) {
  if (m_victory == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(victory);
  m_victory = value;
  if (!signalsDisabled()) {
    emit_signal(victoryModified(), this, value);
  }

  setModified();
}

void Messages::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(actionFailure);
  MODIFIABLE_ACCEPT_VALUE(actorDamage);
  MODIFIABLE_ACCEPT_VALUE(actorDrain);
  MODIFIABLE_ACCEPT_VALUE(actorGain);
  MODIFIABLE_ACCEPT_VALUE(actorLoss);
  MODIFIABLE_ACCEPT_VALUE(actorNoDamage);
  MODIFIABLE_ACCEPT_VALUE(actorNoHit);
  MODIFIABLE_ACCEPT_VALUE(actorRecovery);
  MODIFIABLE_ACCEPT_VALUE(alwaysDash);
  MODIFIABLE_ACCEPT_VALUE(bgmVolume);
  MODIFIABLE_ACCEPT_VALUE(bgsVolume);
  MODIFIABLE_ACCEPT_VALUE(buffAdd);
  MODIFIABLE_ACCEPT_VALUE(buffRemove);
  MODIFIABLE_ACCEPT_VALUE(commandRemember);
  MODIFIABLE_ACCEPT_VALUE(counterAttack);
  MODIFIABLE_ACCEPT_VALUE(criticalToActor);
  MODIFIABLE_ACCEPT_VALUE(criticalToEnemy);
  MODIFIABLE_ACCEPT_VALUE(debuffAdd);
  MODIFIABLE_ACCEPT_VALUE(defeat);
  MODIFIABLE_ACCEPT_VALUE(emerge);
  MODIFIABLE_ACCEPT_VALUE(enemyDamage);
  MODIFIABLE_ACCEPT_VALUE(enemyDrain);
  MODIFIABLE_ACCEPT_VALUE(enemyGain);
  MODIFIABLE_ACCEPT_VALUE(enemyLoss);
  MODIFIABLE_ACCEPT_VALUE(enemyNoDamage);
  MODIFIABLE_ACCEPT_VALUE(enemyNoHit);
  MODIFIABLE_ACCEPT_VALUE(enemyRecovery);
  MODIFIABLE_ACCEPT_VALUE(escapeFailure);
  MODIFIABLE_ACCEPT_VALUE(escapeStart);
  MODIFIABLE_ACCEPT_VALUE(evasion);
  MODIFIABLE_ACCEPT_VALUE(expNext);
  MODIFIABLE_ACCEPT_VALUE(expTotal);
  MODIFIABLE_ACCEPT_VALUE(file);
  MODIFIABLE_ACCEPT_VALUE(levelUp);
  MODIFIABLE_ACCEPT_VALUE(loadMessage);
  MODIFIABLE_ACCEPT_VALUE(magicEvasion);
  MODIFIABLE_ACCEPT_VALUE(magicReflection);
  MODIFIABLE_ACCEPT_VALUE(meVolume);
  MODIFIABLE_ACCEPT_VALUE(obtainExp);
  MODIFIABLE_ACCEPT_VALUE(obtainGold);
  MODIFIABLE_ACCEPT_VALUE(obtainItem);
  MODIFIABLE_ACCEPT_VALUE(obtainSkill);
  MODIFIABLE_ACCEPT_VALUE(partyName);
  MODIFIABLE_ACCEPT_VALUE(possession);
  MODIFIABLE_ACCEPT_VALUE(preemptive);
  MODIFIABLE_ACCEPT_VALUE(saveMessage);
  MODIFIABLE_ACCEPT_VALUE(seVolume);
  MODIFIABLE_ACCEPT_VALUE(substitute);
  MODIFIABLE_ACCEPT_VALUE(surprise);
  MODIFIABLE_ACCEPT_VALUE(useItem);
  MODIFIABLE_ACCEPT_VALUE(victory);
}

void Messages::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(actionFailure);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(actorDamage);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(actorDrain);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(actorGain);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(actorLoss);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(actorNoDamage);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(actorNoHit);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(actorRecovery);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(alwaysDash);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(bgmVolume);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(bgsVolume);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(buffAdd);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(buffRemove);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(commandRemember);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(counterAttack);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(criticalToActor);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(criticalToEnemy);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(debuffAdd);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(defeat);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(emerge);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(enemyDamage);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(enemyDrain);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(enemyGain);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(enemyLoss);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(enemyNoDamage);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(enemyNoHit);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(enemyRecovery);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(escapeFailure);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(escapeStart);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(evasion);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(expNext);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(expTotal);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(file);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(levelUp);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(loadMessage);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(magicEvasion);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(magicReflection);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(meVolume);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(obtainExp);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(obtainGold);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(obtainItem);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(obtainSkill);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(partyName);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(possession);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(preemptive);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(saveMessage);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(seVolume);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(substitute);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(surprise);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(useItem);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(victory);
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

void to_json(nlohmann::ordered_json& to, const Messages& messages) {
  to = {
      {"actionFailure", messages.m_actionFailure},
      {"actorDamage", messages.m_actorDamage},
      {"actorDrain", messages.m_actorDrain},
      {"actorGain", messages.m_actorGain},
      {"actorLoss", messages.m_actorLoss},
      {"actorNoDamage", messages.m_actorNoDamage},
      {"actorNoHit", messages.m_actorNoHit},
      {"actorRecovery", messages.m_actorRecovery},
      {"alwaysDash", messages.m_alwaysDash},
      {"bgmVolume", messages.m_bgmVolume},
      {"bgsVolume", messages.m_bgsVolume},
      {"buffAdd", messages.m_buffAdd},
      {"buffRemove", messages.m_buffRemove},
      {"commandRemember", messages.m_commandRemember},
      {"counterAttack", messages.m_counterAttack},
      {"criticalToActor", messages.m_criticalToActor},
      {"criticalToEnemy", messages.m_criticalToEnemy},
      {"debuffAdd", messages.m_debuffAdd},
      {"defeat", messages.m_defeat},
      {"emerge", messages.m_emerge},
      {"enemyDamage", messages.m_enemyDamage},
      {"enemyDrain", messages.m_enemyDrain},
      {"enemyGain", messages.m_enemyGain},
      {"enemyLoss", messages.m_enemyLoss},
      {"enemyNoDamage", messages.m_enemyNoDamage},
      {"enemyNoHit", messages.m_enemyNoHit},
      {"enemyRecovery", messages.m_enemyRecovery},
      {"escapeFailure", messages.m_escapeFailure},
      {"escapeStart", messages.m_escapeStart},
      {"evasion", messages.m_evasion},
      {"expNext", messages.m_expNext},
      {"expTotal", messages.m_expTotal},
      {"file", messages.m_file},
      {"levelUp", messages.m_levelUp},
      {"loadMessage", messages.m_loadMessage},
      {"magicEvasion", messages.m_magicEvasion},
      {"magicReflection", messages.m_magicReflection},
      {"meVolume", messages.m_meVolume},
      {"obtainExp", messages.m_obtainExp},
      {"obtainGold", messages.m_obtainGold},
      {"obtainItem", messages.m_obtainItem},
      {"obtainSkill", messages.m_obtainSkill},
      {"partyName", messages.m_partyName},
      {"possession", messages.m_possession},
      {"preemptive", messages.m_preemptive},
      {"saveMessage", messages.m_saveMessage},
      {"seVolume", messages.m_seVolume},
      {"substitute", messages.m_substitute},
      {"surprise", messages.m_surprise},
      {"useItem", messages.m_useItem},
      {"victory", messages.m_victory},
  };
}

void from_json(const nlohmann::ordered_json& from, Messages& messages) {
  messages.m_actionFailure = from.value("actionFailure", messages.m_actionFailure);
  messages.m_actorDamage = from.value("actorDamage", messages.m_actorDamage);
  messages.m_actorNoHit = from.value("actorNoHit", messages.m_actorNoHit);
  messages.m_actorDrain = from.value("actorDrain", messages.m_actorDrain);
  messages.m_actorGain = from.value("actorGain", messages.m_actorGain);
  messages.m_actorLoss = from.value("actorLoss", messages.m_actorLoss);
  messages.m_actorNoDamage = from.value("actorNoDamage", messages.m_actorNoDamage);
  messages.m_actorRecovery = from.value("actorRecovery", messages.m_actorRecovery);
  messages.m_alwaysDash = from.value("alwaysDash", messages.m_alwaysDash);
  messages.m_bgmVolume = from.value("bgmVolume", messages.m_bgmVolume);
  messages.m_bgsVolume = from.value("bgsVolume", messages.m_bgsVolume);
  messages.m_buffAdd = from.value("buffAdd", messages.m_buffAdd);
  messages.m_buffRemove = from.value("buffRemove", messages.m_buffRemove);
  messages.m_commandRemember = from.value("commandRemember", messages.m_commandRemember);
  messages.m_counterAttack = from.value("counterAttack", messages.m_counterAttack);
  messages.m_criticalToActor = from.value("criticalToActor", messages.m_criticalToActor);
  messages.m_criticalToEnemy = from.value("criticalToEnemy", messages.m_criticalToEnemy);
  messages.m_debuffAdd = from.value("debuffAdd", messages.m_debuffAdd);
  messages.m_defeat = from.value("defeat", messages.m_defeat);
  messages.m_emerge = from.value("emerge", messages.m_emerge);
  messages.m_enemyDamage = from.value("enemyDamage", messages.m_enemyDamage);
  messages.m_enemyDrain = from.value("enemyDrain", messages.m_enemyDrain);
  messages.m_enemyGain = from.value("enemyGain", messages.m_enemyGain);
  messages.m_enemyLoss = from.value("enemyLoss", messages.m_enemyLoss);
  messages.m_enemyNoDamage = from.value("enemyNoDamage", messages.m_enemyNoDamage);
  messages.m_enemyNoHit = from.value("enemyNoHit", messages.m_enemyNoHit);
  messages.m_enemyRecovery = from.value("enemyRecovery", messages.m_enemyRecovery);
  messages.m_escapeFailure = from.value("escapeFailure", messages.m_escapeFailure);
  messages.m_escapeStart = from.value("escapeStart", messages.m_escapeStart);
  messages.m_evasion = from.value("evasion", messages.m_evasion);
  messages.m_expNext = from.value("expNext", messages.m_expNext);
  messages.m_expTotal = from.value("expTotal", messages.m_expTotal);
  messages.m_file = from.value("file", messages.m_file);
  messages.m_levelUp = from.value("levelUp", messages.m_levelUp);
  messages.m_loadMessage = from.value("loadMessage", messages.m_loadMessage);
  messages.m_magicEvasion = from.value("magicEvasion", messages.m_magicEvasion);
  messages.m_magicReflection = from.value("magicReflection", messages.m_magicReflection);
  messages.m_meVolume = from.value("meVolume", messages.m_meVolume);
  messages.m_obtainExp = from.value("obtainExp", messages.m_obtainExp);
  messages.m_obtainGold = from.value("obtainGold", messages.m_obtainGold);
  messages.m_obtainItem = from.value("obtainItem", messages.m_obtainItem);
  messages.m_obtainSkill = from.value("obtainSkill", messages.m_obtainSkill);
  messages.m_partyName = from.value("partyName", messages.m_partyName);
  messages.m_possession = from.value("possession", messages.m_possession);
  messages.m_preemptive = from.value("preemptive", messages.m_preemptive);
  messages.m_saveMessage = from.value("saveMessage", messages.m_saveMessage);
  messages.m_seVolume = from.value("seVolume", messages.m_seVolume);
  messages.m_substitute = from.value("substitute", messages.m_substitute);
  messages.m_surprise = from.value("surprise", messages.m_surprise);
  messages.m_useItem = from.value("useItem", messages.m_useItem);
  messages.m_victory = from.value("victory", messages.m_victory);
}
