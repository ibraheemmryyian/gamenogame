// Other people's stories, told by what they left behind, and who holds what against whom.
// TRAILS: each part is a scene (drawn `as` one of SCENES in shared/wildlife.js) and its words say where the next one lies:
// {next} becomes a true direction and distance. The last part has something worth the walk.
export const TRAILS = [
  { id: 'collins', name: 'The Collins family', loot: ['medical', 4], parts: [
    { as: 'camp', text: 'Four bedrolls, one of them very small. A school bag says ROSIE COLLINS. In pencil on the lid of the cooler: "Moved on, too much noise here. If you read this, Dad, we went {next}."' },
    { as: 'roadblock', text: 'The Collins car, out of fuel, doors open. A child\'s drawing under the wiper: five people, and an arrow. On the back, in a grown-up hand: "Walking. {next}. Rosie has a cough."' },
    { as: 'triage', text: 'Bed three has a drawing pinned over it. The chart reads R. COLLINS, 7, FEVER. Next line: "Mother refuses to leave her. Father sent for medicine, {next}." There is no third line.' },
    { as: 'graves', text: 'He found the medicine. It is still in the box, unopened, set down between a long grave and a short one. He dug a third beside them, and it is empty. "I am going back for the drawing," says the note.' } ] },
  { id: 'tom', name: 'What Tom knew', loot: ['cabin', 5], parts: [
    { as: 'hunter', text: '"Tom taught me to sit still. Forty minutes and the wood forgets you." The next page: "Tom has a second hide {next}. He says you can see the whole herd from there."' },
    { as: 'hunter', text: 'Two seats, side by side, one worn smooth. "Tom says the dead walk where the deer have walked, because it is easy ground. So we moved the camp off the trail. {next}."' },
    { as: 'camp', text: 'One bedroll cut open from the inside. "He went out after the starlings went up. I counted to a thousand. I am going {next}, it is where he would go."' },
    { as: 'stand', text: 'One rifle, two sets of boots, and a ring of them all round, three deep. The last page: "Tom did not run. I would like it written down somewhere that Tom did not run."' } ] },
  { id: 'courier', name: 'Haven\'s courier', loot: ['police', 5], parts: [
    { as: 'stand', text: 'A Haven armband, and a satchel cut from its strap. "To whoever finds me: the letters matter more than I do. I hid them {next}. Do not take the road."' },
    { as: 'roadblock', text: 'The letters are here, in a biscuit tin. Forty people writing to say they are alive. One is not sealed: "Marta, the bridge people want to trade. They will wait until the new moon, {next}."' },
    { as: 'camp', text: 'They waited. Six cups, and one set apart for a guest. "He is late, or we were wrong about Haven. We leave what we brought {next}, so that nobody can say we did not."' },
    { as: 'hunter', text: 'A tarpaulin weighted down with stones, and string round it tied in a bow, like a present. "For Haven, from the bridge. Next time send two."' } ] },
];
/** what a scene says when somebody has been there since you last looked */
export const AFTER = {
  camp: ['Somebody has slept here since you were last here. The ash is warm on one side, and the pan has been scrubbed.', 'Under the old note there is a new line, in another hand: "Found it like this. Took nothing. Sorry."'],
  stand: ['The brass has been picked up, every piece. Someone is making their own.', 'A coat has been laid over the worst of it.'],
  graves: ['Fresh flowers. You did not bring them.', 'One of the crosses had fallen. It has been put back, straighter than the others.'],
  roadblock: ['The bags are closed now and stood in a row, as if somebody meant to come back for them.', 'The child\'s shoes are gone. Nothing else is.'],
  hunter: ['A new notch in the rail, and fresh crumbs. You are not the only one who watches from here.', '"To whoever keeps coming: leave me one arrow, will you."'],
  triage: ['The empty body bag has been closed.', 'Somebody has started a fourth queue.'],
};
/** What people of the outer places hold for, or against, somebody else. When `about` is dead: `then` is what `who` says to
 *  whoever did it, `op` how they feel about them from then on, `gift` what they press into their hands; `else` when it was the dead */
export const TIES = [
  { who: 'Samuel Marlow', about: 'Rudy Strand', before: 'Our boy stopped at the Greyfield for one night, in the first winter. Rudy Strand told me he left early. My boy never got up early in his life.', then: 'It was you who dealt with Rudy Strand. I should have done it, and I sat here counting hands. Take this.', op: 70, gift: [['rifle', 1], ['ammo_762', 10]], else: 'They tell me Rudy Strand is dead. I thought it would feel like something.' },
  { who: 'Colleen Strand', about: 'Rudy Strand', then: 'He was my brother. I know what he did. Go away from here, and do not tell me about it.', op: -60, else: 'My brother is dead. I have unlocked all the doors.' },
  { who: 'Pilar Sandoval', about: 'Nico Sandoval', then: 'You. You killed my son.', op: -100, war: 1, else: 'Nico is under the trees at the end of the row. He would have liked the shade.' },
  { who: 'Nico Sandoval', about: 'Pilar Sandoval', then: 'You killed my mother.', op: -100, war: 1, else: 'I still pick at dawn. She would shout at me if I did not.' },
  { who: 'Edith Marlow', about: 'Samuel Marlow', then: 'I heard the shot from the kitchen. I will not wave at you again.', op: -80, else: 'He is behind the house. I go on setting two plates.' },
  { who: 'Edith Marlow', about: 'Harlan Creed', before: 'My sister was on the south road when Creed and his Dogs came through. Nine of them went out to stop him. One came back to tell me.', then: 'Creed is dead, and it was you? Sit down. No, sit. This was my sister\'s, and you are going to take it.', op: 80, gift: [['carbine', 1], ['ammo_556', 45]], else: 'Creed is dead, they say. I baked something. I had forgotten how.' },
  { who: 'Dorothea Finch', about: 'Wendell Grady', before: 'If you go by Blackwater, tell Wendell he still owes me a fish.', then: 'You killed Wendell Grady. He never hurt a thing that did not have gills. Get off my runway.', op: -90, else: 'Wendell is gone, they say. I keep looking at the lake when I should be looking at the sky.' },
  { who: 'Wendell Grady', about: 'Dorothea Finch', before: 'Dorothea at the airfield says I owe her a fish. I owe her three.', then: 'You shot an old woman in a chair.', op: -90, else: 'No light in the tower any more. I leave a fish on the jetty Sundays anyway.' },
];
/** who comes after you, and what they say first: {name} is the one you killed, {you} is you */
export const PAYBACK = ['{you}! That is them. That is the one who killed {name}.', 'You remember {name}? We do.', '{name} was one of ours. Look at me, {you}.'];
export const THANKS = ['It is you! I have been carrying this for days in case I saw you.', 'You tied my leg by the road. I said I would not forget your face.', 'I am walking again. This is yours, I will not hear a no.'];
/** two people settling something between them, and what the one left standing says about it */
export const QUARRELS = ['They sold us out for a tin of peaches. Eleven people.', 'They took the boat and left us on the bank. I swam. My brother did not.', 'We shared a fire for a year. Then the food ran out and I found out who I had been sharing it with.', 'It was over nothing. God help me, it was over a coat.'];
