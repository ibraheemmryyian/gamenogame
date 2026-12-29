// Who and what belongs to each of the outer country's eight places: the people who stayed, the animals that moved in, and
// what happened there. Keyed by the site ids in shared/places.js, so a place can move or be left out and nothing breaks.
// The server plays it (server/game/placelife.js); a client needs none of it.
// The story has people of its own behind some of these doors (server/game/sides.js): these live beside them, and say so.
//   folk    [name, sex, dispo, trade goods, line when you walk up, line when you talk]
//   wild    animals and birds that are always there: [kind, dx, dz in metres from the place's centre]
//   scene   one thing to find, drawn as one of the SCENES in shared/wildlife.js (`as`), with its own words
export const PLACE_LIFE = {
  millbrook: {
    folk: [
      ['Edith Marlow', 'f', 'friendly', [['potato', 4], ['cloth', 3]], 'Wipe your feet. I am joking. Mostly.', 'Millbrook had four hundred people. Now it has us, and Odile behind her boards with the children. She does the lamps. I do the waving.'],
      ['Samuel Marlow', 'm', 'wary', [['nails', 20], ['beans', 2]], 'That is my street you are on.', 'My wife waves at everybody. I count their hands.'],
    ],
    wild: [['dog', 62, 52], ['pigeon', 0, -20], ['rabbit', -66, 60]],
    scene: { as: 'triage', name: 'Millbrook clinic tent', notes: ['The list has every house in the village on it. A tick for each one checked, a line for each one emptied. Two ticks have no line: both say Marlow.'] },
  },
  airfield: {
    folk: [['Dorothea Finch', 'f', 'friendly', [['electronics', 2], ['soda', 2]], 'You are standing on a runway. Look both ways.', 'I flew mail for thirty years. Idris sits by his sealed door and listens. I sit in the tower and watch the sky. We meet for tea.']],
    wild: [['rabbit', -30, 40], ['crow', 40, 10], ['deer', -95, 62]],
    scene: { as: 'roadblock', name: 'Last boarding line', notes: ['Suitcases in a straight line up to a yellow stripe, each with a number chalked on it. The numbers go up to 214. The plane had forty seats.'] },
  },
  ironworks: {
    folk: [],
    wild: [['rat', -10, 20], ['rat', 26, -18], ['pigeon', 10, 0], ['dog', -46, 44]],
    scene: { as: 'stand', name: 'The day shift', notes: ['The day shift held the gate they had been told to keep open. Afterwards somebody from the night shift came out and laid a welding mask over each face.'] },
  },
  orchard: {
    folk: [
      ['Pilar Sandoval', 'f', 'friendly', [['apple', 6], ['jerky', 2]], 'Take an apple. Take two. They only rot.', 'Hearne and his girl keep the house and argue. We keep the trees. We pick at dawn, before the deer come in.'],
      ['Nico Sandoval', 'm', 'friendly', [['apple', 5]], 'My mother says to say hello. So, hello.', 'If the starlings go up at the far end I stop picking and lie down. It has worked every time so far.'],
    ],
    wild: [['deer', -40, 20], ['starling', -40, -30], ['starling', -30, 40], ['boar', -66, -62], ['fox', 40, 62]],
    scene: { as: 'graves', name: 'The end of the row', notes: ['Three crosses made from picking ladders. Apples have been left on two of them, fresh. The third has been left alone on purpose.'] },
  },
  motel: {
    folk: [
      ['Rudy Strand', 'm', 'treacherous', [['soda', 3], ['cloth', 2]], 'Welcome to the Greyfield! Rooms are free. Just knock.', 'Stay as long as you like. People do. Put your bag down, you must be tired.'],
      ['Colleen Strand', 'f', 'wary', [['water', 2], ['painkillers', 1]], 'We are full.', 'You did not hear this from me. Do not turn your back on my brother. And leave twelve alone, the man in there is not well.'],
    ],
    wild: [['crow', 24, 30], ['rat', -20, 18], ['fox', 40, -36]],
    scene: { as: 'roadblock', name: 'Lost property', notes: ['Eleven bags behind the motel, all different, all packed by people who meant to leave in the morning. The guest book has eleven names. Nobody has signed out.'] },
  },
  blackwater: {
    folk: [['Wendell Grady', 'm', 'friendly', [['jerky', 5], ['water', 2]], 'Shh. You will scare the fish.', 'Cormac ferries, I fish, and we do not ask each other things. They walk in after me sometimes and just keep walking. I would not swim.']],
    wild: [['duck', -46, 40], ['duck', -60, 66], ['crow', 20, -30]],
    scene: { as: 'camp', name: 'The far bank', notes: ['Two boats were tied here. The rope of the first is cut clean. The rope of the second is chewed.'] },
  },
  quarry: {
    folk: [],
    wild: [['crow', 0, 22], ['crow', -30, -20], ['fox', 30, 48], ['rabbit', -50, -50]],
    scene: { as: 'graves', name: 'The pit crew', notes: ['One long mound and one shovel. "We dug it for them. Then we were fewer, and it was still the right size."'] },
  },
  station: {
    folk: [],
    wild: [['dog', -40, 40], ['pigeon', 10, -20], ['rat', 0, 16]],
    scene: { as: 'triage', name: 'Kestrel boarding tent', notes: ['Two doors, marked STAY and GO. The floor in front of one is worn. The other has never been opened.'] },
  },
};
/** who takes over a place whose people are gone: a line each, for whoever walked in */
export const NEWCOMER = ['It was empty when we got here. That is all I know.', 'I found their coats still on the hooks. I try not to look at them.', 'Somebody kept this place well. I am trying to.'];
/** a hurt stranger by the road. The real ones have bled on the way there: look at the ground before you kneel */
export const HURT = {
  call: ['Hey! Over here. Please, I cannot get up.', 'Is somebody there? I need help.', 'Do not go. Please. It is only my leg.'],
  ask: 'It went right through the leg. I have got nothing left to tie round it.',
  thanks: ['I thought nobody would stop. Thank you.', 'I will not forget your face.', 'You did not have to do that.'],
};
/** eight directions, +z is south */
export const bearing = (dx, dz) => ['south', 'south-east', 'east', 'north-east', 'north', 'north-west', 'west', 'south-west'][Math.round((Math.atan2(dx, dz) + Math.PI * 2) / (Math.PI / 4)) % 8];
