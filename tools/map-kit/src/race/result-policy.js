// @ts-check

/** @typedef {{online:boolean, illegal:boolean, hasAi:boolean, practice:boolean, challenge:boolean}} FinishContext */

/** Keep file challenges, AI results, practice and personal records separate.
 * @param {FinishContext} context
 */
export function resultPolicy({ online, illegal, hasAi, practice, challenge }) {
  const solo = !online && !illegal && !hasAi && !practice;
  return {
    completion: practice ? 'practice' : 'full',
    personalEligible: solo && !challenge,
    challengeEligible: solo && challenge,
    unranked: illegal || hasAi || challenge,
    showAdvice: !online && !practice && !illegal && !challenge,
    recordReplay: !practice,
  };
}
