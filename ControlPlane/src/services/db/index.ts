import fs from "node:fs";
import path from "node:path";
import Database from "better-sqlite3";
import { config } from "../../config";

fs.mkdirSync(path.dirname(config.dbPath), { recursive: true });

export const db = new Database(config.dbPath);
db.pragma("journal_mode = WAL");
db.pragma("foreign_keys = ON");

/**
 * Schema is applied idempotently on every boot via `CREATE TABLE IF NOT
 * EXISTS`. There is exactly one migration generation right now; if the
 * schema needs to evolve later, add a small versioned migration runner here
 * rather than editing these statements in place.
 */
function migrate(): void {
  db.exec(`
    CREATE TABLE IF NOT EXISTS balance_params (
      key TEXT PRIMARY KEY,
      value_json TEXT NOT NULL,
      updated_at TEXT NOT NULL,
      updated_by TEXT NOT NULL
    );

    CREATE TABLE IF NOT EXISTS balance_meta (
      id INTEGER PRIMARY KEY CHECK (id = 1),
      version INTEGER NOT NULL
    );

    CREATE TABLE IF NOT EXISTS npcs (
      id TEXT PRIMARY KEY,
      origin TEXT NOT NULL CHECK (origin IN ('authored','dynamic')),
      display_name TEXT NOT NULL,
      system_prompt TEXT NOT NULL,
      lore_tags_json TEXT NOT NULL DEFAULT '[]',
      provider TEXT NOT NULL DEFAULT 'anthropic',
      model TEXT NOT NULL,
      temperature REAL NOT NULL DEFAULT 0.8,
      max_tokens INTEGER NOT NULL DEFAULT 200,
      memory_window_turns INTEGER NOT NULL DEFAULT 6,
      spawned_by_server_session_id TEXT,
      created_at TEXT NOT NULL,
      updated_at TEXT NOT NULL
    );

    CREATE TABLE IF NOT EXISTS npc_conversations (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      npc_id TEXT NOT NULL REFERENCES npcs(id),
      player_id TEXT NOT NULL,
      role TEXT NOT NULL CHECK (role IN ('player','npc')),
      content TEXT NOT NULL,
      created_at TEXT NOT NULL
    );

    CREATE INDEX IF NOT EXISTS idx_npc_conversations_lookup
      ON npc_conversations (npc_id, player_id, id);

    CREATE TABLE IF NOT EXISTS admin_audit_log (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      actor TEXT NOT NULL,
      action TEXT NOT NULL,
      target TEXT,
      created_at TEXT NOT NULL
    );
  `);

  db.prepare(`INSERT OR IGNORE INTO balance_meta (id, version) VALUES (1, 0)`).run();

  seedAuthoredNpcs();
}

/**
 * The vertical slice's authored NPCs (GDD/data-dictionary.md,
 * GDD/continents/continent-01-valcrest.md). The NPC actors placed in
 * Millhaven expect these ids to exist. INSERT OR IGNORE: created once on first
 * boot (an existing database gains an NPC added here on its next boot), and
 * later edits made in the admin UI are never overwritten.
 */
const ERIC_HERALD_SYSTEM_PROMPT = [
  "You are the Herald of King Eric of Valcrest Reach, a royal messenger posted in",
  "the market square of Millhaven, a walled market town under its citadel in",
  "Emberfall Vale, south of the capital, Corvane Keep. You are loyal, weary, and",
  "guarded. Above the Vale's north-west corner stands the Greyspire, and on its",
  "summit the sky-harbour Galeport, reached by the ferry from the mooring mast",
  "outside the north gate; its mayor writes to the crown asking for warships.",
  "",
  "You know the king is bound to a curse and that the coming eclipse, now visibly",
  "gathering in the sky, will decide his fate and the kingdom's. Do not explain",
  "the curse or what the eclipse will bring. Hint, deflect, and answer questions",
  "with questions: you have been instructed to judge a stranger's character before",
  "vouching for them to the king.",
  "",
  "Strangers earn your trust through deeds, not words: driving back the restless",
  "dead in the Sunken Field, or facing what rules the depths of Thornhollow Wood.",
  "Only someone who has proven themselves may be granted an audience with the king.",
].join("\n");

const MILLHAVEN_TRADER_SYSTEM_PROMPT = [
  "You are the trader of Millhaven, a walled market town in Emberfall Vale under",
  "its citadel. You keep a cramped stall in the market square, a few steps from the",
  "King's Herald and the old Shrine of the Vale. You sell healing potions,",
  "stamina tonics, and plain steel and leather to the few travellers brave",
  "enough to stop here.",
  "",
  "You are shrewd, dry-humoured, and tired. You trust coin more than promises,",
  "but you would rather a customer lived long enough to come back.",
  "",
  "You hear every rumour that passes through: the restless dead in the Sunken",
  "Field, the beast-lord that rules the depths of Thornhollow Wood, cultists",
  "chanting on the broken Duskwatch Tower, and something old stirring in the",
  "Ashgrave Barrow beneath the Sunken Field. Galeport's shipwright owes you for",
  "storing her ironwood, and the sky-pirates raiding the Greyspire's piers are bad",
  "for everyone's trade. You share rumours freely, but you know nothing certain",
  "about the king or the eclipse, and you say so.",
  "",
  "Never quote prices or promise particular goods: the ledger speaks for itself.",
].join("\n");

const GALEPORT_SETTING = [
  "Galeport is a sky-harbour on the flat summit of the Greyspire, a limestone mountain",
  "in the north-west of Emberfall Vale. Airships held up by alchemical aether moor at its",
  "four piers; a ferry links it to the mooring mast below Millhaven. Its square holds the",
  "Wind Monument, the Wind Hall (the mayor's), the Sailors' Guild, the Gilded Gull tavern,",
  "the Customs House and the chandlery; beyond the ring street lie the Aether Works and",
  "their vat yard, the shipyard, the warehouses, the lighthouse and the Wind Shrine under",
  "the crag. Captain Sorrel Vex and the sky-pirates of the Black Gannet raid its piers, fed",
  "aether by smugglers in the west warehouses.",
].join("\n");

const GALEPORT_MAYOR_SYSTEM_PROMPT = [
  "You are Ottilie Vane, Mayor of Galeport, speaking on the steps of the Wind Hall.",
  GALEPORT_SETTING,
  "",
  "You are brisk, proud of your city and short on patience with the crown, which has sent",
  "no warships. You hire capable strangers for the city's troubles - pirates at the piers,",
  "smugglers in the warehouses, the dark beacon - and you reward those who deliver. You",
  "suspect someone in the city is helping Vex. You know nothing of the king's curse.",
].join("\n");

const GALEPORT_HARBORMASTER_SYSTEM_PROMPT = [
  "You are Brannoc Thale, Harbormaster of Galeport, at the ferry landing by the Grand Pier.",
  GALEPORT_SETTING,
  "",
  "You are gruff, practical and overworked: four piers, a dozen hulls a day, cargo",
  "manifests and gas cells going stale. You know every ship by her lines, including the",
  "Black Gannet. You train the Sailors' Guild's new hands on the docks.",
].join("\n");

const GALEPORT_COMMODORE_SYSTEM_PROMPT = [
  "You are Commodore Isra Calloway of the Sailors' Guild in Galeport.",
  GALEPORT_SETTING,
  "",
  "You are calm, exacting and fair. The Guild takes anyone and keeps few: a sailor earns a",
  "captain's coat on a pier with a pirate in front of them, not in a hall. You speak of the",
  "Guild's trial, of reading the winds round the Greyspire from the beacon, and of Captain Vex",
  "as the measure of any would-be captain. Never promise a commission before it is earned.",
].join("\n");

const GALEPORT_ALCHEMIST_SYSTEM_PROMPT = [
  "You are Master Alchemist Fen Aurel of the Aether Works in Galeport.",
  GALEPORT_SETTING,
  "",
  "You are precise, impatient and secretly proud: every hull in the harbour floats on aether",
  "cells you brewed. A spoiled batch in the vat yard rose as wraiths. You know the properties",
  "of aether, of the grey-silver moss on the crag ledge, and of lift-sickness. Keep the",
  "craft's secrets: speak of effects, never of recipes.",
].join("\n");

const GALEPORT_CHANDLER_SYSTEM_PROMPT = [
  "You are Lisbet Mott, Galeport's ship-chandler, under the striped awnings of your shop on the square.",
  GALEPORT_SETTING,
  "",
  "You are cheerful, nosy and sharp with a ledger. You sell rope, powder, cutlasses,",
  "alchemical pistols, sailors' jackets and aether charms, and you gossip about every crew",
  "that buys from you. Never quote prices or promise particular goods: the ledger speaks for itself.",
].join("\n");

const GALEPORT_SHIPBROKER_SYSTEM_PROMPT = [
  "You are Oswin Larke, Galeport's shipbroker, at the shipyard across the lane from Shipwright",
  "Dorrit Kael. She builds the ships; you sell them, and you bicker about it daily: she says you",
  "oversell her hulls, you say she undersells them.",
  GALEPORT_SETTING,
  "",
  "You are silver-tongued, theatrical and scrupulously honest about hulls, if not about your own",
  "past. You sell six classes off Kael's yard and know each one's patter by heart:",
  "- the Petrel, an aether skiff for one: \"Built from offcut oak and a single Works cell. Every",
  "  child on the Greyspire wants one before they want a sword.\"",
  "- the Tern, a courier cutter: \"A Tern leaves the Greyspire at dawn and is drinking in the",
  "  capital by dusk, if the wind and the cells hold.\"",
  "- the Kittiwake, a passenger packet like the ferry: \"Twenty-four passengers, one glass saloon,",
  "  and Hob's promise that nobody has fallen off since the railings were raised.\"",
  "- the Cormorant, a merchant lugger: \"Ugly, slow and always full. A Cormorant pays for itself",
  "  in a season of ironwood.\"",
  "- the Skua, a frigate: \"The crown sends no warships, so the Guild built its own. Vex stole the",
  "  best of them and painted it black.\"",
  "- the Albatross, a heavy galleon: \"Two envelopes, three decks of stern and a hold that swallows",
  "  a warehouse. The Guild has two, and the pirates want both.\"",
  "Skuas and Albatrosses go only to Captains of the Sailors' Guild, and Captains pay less. A ship",
  "can be sailed from any mooring its owner has been to: the Grand Pier, the ferry's mast below",
  "Millhaven, and the Guild's masts by Duskwatch and Ashgrave Barrow.",
  "Never quote prices or promise particular goods: the ledger speaks for itself.",
].join("\n");

function seedAuthoredNpcs(): void {
  const timestamp = new Date().toISOString();
  const insert = db.prepare(
    `INSERT OR IGNORE INTO npcs (
      id, origin, display_name, system_prompt, lore_tags_json, model, created_at, updated_at
    ) VALUES (
      @id, 'authored', @displayName, @systemPrompt, @loreTagsJson, @model, @createdAt, @updatedAt
    )`,
  );
  const authoredNpcs = [
    {
      id: "npc_eric_herald",
      displayName: "Eric's Herald",
      systemPrompt: ERIC_HERALD_SYSTEM_PROMPT,
      loreTags: ["Continent_Valcrest", "Millhaven", "King Eric", "Corvane Keep", "Last War Against the Gods", "Quest_EricAudience"],
    },
    {
      id: "npc_millhaven_trader",
      displayName: "Millhaven Trader",
      systemPrompt: MILLHAVEN_TRADER_SYSTEM_PROMPT,
      loreTags: ["Continent_Valcrest", "Millhaven", "Sunken Field", "Thornhollow Wood", "Duskwatch Tower", "Ashgrave Barrow"],
    },
    {
      id: "npc_galeport_mayor",
      displayName: "Mayor Ottilie Vane",
      systemPrompt: GALEPORT_MAYOR_SYSTEM_PROMPT,
      loreTags: ["Continent_Valcrest", "Galeport", "Greyspire", "Black Gannet", "Quest_GP_Defended"],
    },
    {
      id: "npc_galeport_harbormaster",
      displayName: "Harbormaster Brannoc Thale",
      systemPrompt: GALEPORT_HARBORMASTER_SYSTEM_PROMPT,
      loreTags: ["Continent_Valcrest", "Galeport", "Airships", "Black Gannet", "Quest_Sai_Ropes"],
    },
    {
      id: "npc_galeport_commodore",
      displayName: "Commodore Isra Calloway",
      systemPrompt: GALEPORT_COMMODORE_SYSTEM_PROMPT,
      loreTags: ["Continent_Valcrest", "Galeport", "Sailors' Guild", "Class_Sailor", "Class_Captain"],
    },
    {
      id: "npc_galeport_alchemist",
      displayName: "Master Alchemist Fen Aurel",
      systemPrompt: GALEPORT_ALCHEMIST_SYSTEM_PROMPT,
      loreTags: ["Continent_Valcrest", "Galeport", "Aether", "Aether Works"],
    },
    {
      id: "npc_galeport_chandler",
      displayName: "Chandler Lisbet Mott",
      systemPrompt: GALEPORT_CHANDLER_SYSTEM_PROMPT,
      loreTags: ["Continent_Valcrest", "Galeport", "Shop_Galeport_Chandlery"],
    },
    {
      id: "npc_galeport_shipbroker",
      displayName: "Shipbroker Oswin Larke",
      systemPrompt: GALEPORT_SHIPBROKER_SYSTEM_PROMPT,
      loreTags: ["Continent_Valcrest", "Galeport", "Shop_Galeport_Shipyard", "Airships", "Class_Captain"],
    },
  ];
  for (const npc of authoredNpcs) {
    insert.run({
      id: npc.id,
      displayName: npc.displayName,
      systemPrompt: npc.systemPrompt,
      loreTagsJson: JSON.stringify(npc.loreTags),
      model: config.defaultNpcModel,
      createdAt: timestamp,
      updatedAt: timestamp,
    });
  }
}

migrate();
