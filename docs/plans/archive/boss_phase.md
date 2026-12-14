# boss phases

boss can have multiple phases

boss will acquire new skill in subsequent phases

save initial/max boss health.

## skill gated by phase

exanple
```
skill skill_name rate=9 phase=2
skill skill_name rate=9 phase=2,3
phase swith at 75%, 50%, 25%  # define 4 phases
phase swith at 50%, 25%       # define 3 phases
```

initial boss phase is 1.
skills by default are for all phases unless specified

## new skills 

- teleport (boss flashes blue, longer tell, disapears then flashes blue next to the player )
- meteor shower (multiple meteor)
- ice storn (multiple ice_spike)
- firewall (long streak of fire in a line)
    - telegraph are red square on the floor. longer teller
    - fire will appear one square at a time
    - deal damage to player, monster and boss unless immune to fire


