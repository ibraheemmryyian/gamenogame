// The people in the eight outer places (shared/places.js). Each place has something to read and then somebody, or
// something, that needs a decision. What is chosen is shared by the whole server, cannot be taken back, changes what
// comes later (who lives at Haven, how hard the last night is) and is remembered when the story ends.
// Words and rules only: server/game/story.js walks the player through them.

/** `note` and `who` are [building type, which one] at the place. An option may need items, sends people to Haven
 *  (`join`), counts towards Haven's growth (`haven`), and leaves `fate`, the line told at the end. */
export const SIDES = [
  { id: 'millbrook', title: 'The lamps of Millbrook', note: ['police', 0], read: 'Read the duty log', who: ['house', 4], meet: 'Speak through the boarded door',
    log: 'Constable Ferris, last entry: "Odile Renn has taken the Aldine children into one of the houses and boarded the door. I told her to come with us. She said somebody has to light the lamps for whoever is still coming home."',
    name: 'Odile Renn', ask: 'I kept them alive on tins and stories, and the tins are gone. Haven, you say? They would have to eat on the way.',
    options: [
      { id: 'bring', text: 'Feed them and send them to Haven', needs: { beans: 4 }, haven: 3, join: { name: 'Odile Renn', sex: 'f', role: 'teacher', line: 'The Aldine children want to know if you saw their house.' },
        say: 'Then we go at first light. Thank you.', fate: 'Odile Renn teaches in Haven. The Aldine children sleep through the night now.' },
      { id: 'stay', text: 'Leave them food and let her keep her lamps', needs: { beans: 2 }, gift: [['bandage', 3], ['water', 3]],
        say: 'Somebody has to. Take these, we will not need them all.', fate: 'Odile still lights the lamps in Millbrook. Travellers say a lit street is one worth reaching.' },
    ] },
  { id: 'airfield', title: 'Flight nine', note: ['police', 0], read: 'Read the quarantine log', who: ['warehouse', 1], meet: 'Talk to the man by the sealed door',
    log: 'Quarantine log, Cutler Airfield: "Flight nine landed with thirty-one aboard, two of them bitten. Hangar two is sealed from outside with the cargo still in it. I can hear them knocking."',
    name: 'Sergeant Idris Cole', ask: 'I shut that door. Thirty-one people, and the army\'s crates with them. Open it and you get both. I have not been able to walk away.',
    options: [
      { id: 'burn', text: 'Burn the hangar', needs: { molotov: 1 }, haven: 2, join: { name: 'Idris Cole', sex: 'm', role: 'guard', gun: 'carbine', ammo: 'ammo_556', line: 'Quiet nights. I am still not used to them.' },
        say: 'Thirty-one. I will say their names on the way to Haven.', fate: 'Idris Cole watched the hangar burn to the end, then walked to Haven and asked for a post on the wall.' },
      { id: 'open', text: 'Open the door and take the crates', loot: [['ammo_556', 60], ['ammo_762', 20], ['medkit', 2]], loud: true, dead: 15,
        say: 'God forgive the pair of us. Grab what you can and run.', fate: 'The hangar at Cutler stands open. What was in it has walked off into the country.' },
      { id: 'leave', text: 'Leave it sealed', say: 'Then I will keep listening to them.', fate: 'The knocking at Cutler has not stopped.' },
    ] },
  { id: 'ironworks', title: 'The night shift', note: ['hardware', 0], read: 'Read the chalk on the wall', who: ['warehouse', 3], meet: 'Knock twice',
    log: 'Chalked on a furnace door: "Night shift stays until relief comes. S. Okafor has the keys and the welder. If you are relief, knock twice."',
    name: 'Sabine Okafor', ask: 'Relief. Three weeks late. I can make Haven\'s gates hold anything, if somebody feeds my welder one last time.',
    options: [
      { id: 'weld', text: 'Fuel the welder and bring her to Haven', needs: { fuel: 1 }, haven: 4, plate: true, join: { name: 'Sabine Okafor', sex: 'f', role: 'smith', line: 'Those gates will outlast both of us.' },
        say: 'Give me a day with your gates.', fate: 'Sabine Okafor plated Haven\'s gates. She says relief came, in the end.' },
      { id: 'scrap', text: 'Ask for her steel and move on', gift: [['sheet_metal', 6], ['nails', 40], ['scrap', 8]],
        say: 'Take it. Somebody should get some use out of it.', fate: 'Sabine Okafor gave away her steel and went back to waiting for relief.' },
    ] },
  { id: 'orchard', title: 'What the bees left', note: ['house', 0], read: 'Read the hive ledger', who: ['barn', 0], meet: 'Talk to the orchard keeper',
    log: 'A ledger of hive weights, and in the margin: "Wren wants to leave. She is nineteen. If I let her go I lose the orchard, and if I do not, I lose her."',
    name: 'Tobiah Hearne', ask: 'She wants your Haven. I want my trees. Tell me which of us is being a fool.',
    options: [
      { id: 'wren', text: 'Take Wren to Haven', haven: 2, join: { name: 'Wren Hearne', sex: 'f', role: 'gardener', line: 'If you go past the orchard, tell him the beans came up.' },
        say: 'Then go. Before I find something else to say.', fate: 'Wren Hearne runs Haven\'s garden and writes to her father when anyone is going that way.' },
      { id: 'fence', text: 'Help them fence the orchard', needs: { plank: 12, nails: 20 }, haven: 3, apples: true,
        say: 'A fence. All this time we only needed a fence. Haven will have apples.', fate: 'The Hearnes held the orchard. Apples come to Haven by the sack.' },
    ] },
  { id: 'motel', title: 'Room twelve', note: ['store', 0], read: 'Read the note under the door', who: ['apartment', 0], meet: 'Knock on room twelve', days: 2,
    log: 'A child\'s writing: "He is hot since Tuesday. He says it is a scratch. I am eight and I know what a bite looks like."',
    name: 'Jonah Vale', ask: 'Keep your voice down, she is listening. It is a bite. With the right pills I have a chance. Without them, take her and go.',
    late: 'Nobody came back to room twelve in time.',
    options: [
      { id: 'cure', text: 'Give him the antibiotics', needs: { antibiotics: 2 }, haven: 4, join: { name: 'Jonah Vale', sex: 'm', role: 'guard', gun: 'shotgun', ammo: 'ammo_12g', line: 'June is asleep. That is your doing.' },
        say: 'You did not have to do that. We will walk to Haven when I can stand.', fate: 'Jonah Vale lived. He keeps watch at night so June can sleep.' },
      { id: 'take', text: 'Take June to Haven and leave him', haven: 1, say: 'Good. Go now, while she still thinks I am coming.', fate: 'June Vale lives in Haven. She still asks whether the motel has a telephone.' },
    ] },
  { id: 'blackwater', title: 'The ferryman\'s tally', note: ['store', 0], read: 'Read the tally in the tin', who: ['cabin', 3], meet: 'Talk to the ferryman',
    log: 'A tally kept in a tin: rounds in, rounds out, week after week. Where a buyer should be named there is a drawing of a dog\'s head.',
    name: 'Cormac Reid', ask: 'I sell to the Dogs so the Dogs do not come here. Are you going to run and tell Marta Voss?',
    options: [
      { id: 'tell', text: 'Tell Haven', haven: 2, rep: 12, say: 'You have killed me. You know that.', fate: 'Cormac Reid\'s boat was found burned out. The Dogs are short of rounds.' },
      { id: 'keep', text: 'Keep his secret, for a share', gift: [['ammo_9mm', 40], ['ammo_12g', 16]], dead: 20,
        say: 'Sensible. Here is yours.', fate: 'Cormac still trades both ways. Somebody sold the night of the beacon.' },
    ] },
  { id: 'quarry', title: 'Under the pit', note: ['hardware', 0], read: 'Read the blasting book', who: ['cabin', 0], meet: 'Talk to the man with the bad leg',
    log: 'Blasting book: "Charges are laid along the haul road and not fired. If something big ever comes down it toward the valley, one man with a spark could stop it. L. Ferrante."',
    name: 'Luca Ferrante', ask: 'The charges are still good. Get me parts and I will wire them for the night you need them. Or patch this leg and I will limp home with you. I cannot do both.',
    options: [
      { id: 'wire', text: 'Bring parts and have him wire the charges', needs: { electronics: 4 }, haven: 1, charges: true,
        say: 'Light your beacon when you like. I will be listening.', fate: 'Luca Ferrante blew the haul road on the night of the beacon.' },
      { id: 'carry', text: 'Patch his leg and walk him home', needs: { bandage: 3 }, haven: 3, join: { name: 'Luca Ferrante', sex: 'm', role: 'carpenter', line: 'The leg is fine. Do not look at the leg.' },
        say: 'Slowly, then.', fate: 'Luca Ferrante builds for Haven, one careful step at a time.' },
    ] },
  { id: 'station', title: 'Who is Kestrel', note: ['police', 0], read: 'Read the station log', who: ['barracks', 0], meet: 'Open the pilot\'s locker',
    log: 'Station log: "Three pilots, then two. Now it is me and one airframe, and the drops go on because somebody has to be heard overhead. Fuel for eleven more flights."',
    name: 'The pilot\'s locker', ask: 'Her spare flight jacket, a photograph of three people in front of a helicopter, and an empty jerrycan with "please" written on it.',
    options: [
      { id: 'fuel', text: 'Fill her cans', needs: { fuel: 2 }, haven: 2, early: true,
        say: 'You leave the cans where she will find them.', fate: 'Kestrel found the fuel. She says she owes somebody at Haven a drink.' },
      { id: 'strip', text: 'Take what the station has', gift: [['ammo_556', 45], ['medkit', 1], ['beans', 6]],
        say: 'There is not much left when you are done.', fate: 'Kestrel found her station stripped. She came anyway.' },
    ] },
];

/** what the radio says in the morning, by how far the story has got */
export const RADIO = {
  static: ['...static, and under it somebody counting slowly to thirty-one.', '...if you can hear this, leave a lamp in the window.'],
  walls: ['Haven, Kestrel. I heard something that sounded like you. Say again.', '...the Quarry Dogs are asking who has been hammering all night.'],
  bill: ['Kestrel. I cannot set down blind. Tell me you are clean.', '...anyone near Cutler, the knocking carries at night.'],
  aerial: ['You are breaking up, Haven. Get yourself a longer ear.', '...Harlow furnaces are cold. Is anybody relieving the night shift?'],
  climb: ['I can almost hear you. Higher.', '...from the top of the glass towers you can see both lakes.'],
  lights: ['Without lights I will not find you in the dark. My station has a set.', '...Dogs to all Dogs: something is being built at Haven.'],
  hold: ['Say when, Haven. I will come.', 'I have flown over your walls. They look smaller from up here.'],
  done: ['Morning, Haven. Still there? Good.', 'Kestrel to all stations: there is a place that held. It is worth the walk.'],
};
