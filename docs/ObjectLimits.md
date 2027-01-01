# Project object limits

To limit how many objects the editor can create, close the project and
add an `objectLimits` entry to its `oreconfig/config.json`. Keep any other
settings in that file. Reopen the project to load the changes.

```json
{
  "objectLimits": {
    "actors": 1200,
    "items": 600,
    "troopMembers": 12,
    "maps": 400,
    "events": 800,
    "switches": 12000,
    "variables": 8000
  }
}
```

Each key is optional. Use a positive whole number up to 2147483646.
Removing a key restores its default. Invalid values also use the default.

| Keys | Default |
| --- | --- |
| `actors`, `classes`, `skills`, `items`, `weapons`, `armors`, `enemies`, `troops`, `states`, `animations`, `tilesets`, `commonEvents`, `maps` | No RPG Maker count cap |
| `switches`, `variables` | 9999 each in the name picker |
| `events` | Manual IDs up to 1,000,000. Automatic merge IDs have no RPG Maker cap. |
| `troopMembers` | 8 per troop |

A limit controls growth. Lowering it leaves existing data intact. Use
**Change Maximum** to resize a database list explicitly. Map limits count
maps, skipping gaps in map IDs. A multi-map insertion must fit as a whole.

When merging maps, `events` sets the highest destination event ID. ORE reserves
manual IDs first, then fills unused slots in map order. If the events cannot
fit, remove a map or raise the limit before merging.

These settings affect ORE only. Check that your engine and plugins can
handle larger collections before raising a limit. Large lists still need
memory for every entry.
