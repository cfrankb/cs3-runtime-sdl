# boss hitbox addendum

consume this document. provide feedback. 
await maintainer response. create implementation plan.
do not modify code without express permisison.

# regular bosses

boss has a primary hitbox (collision box) which also serves as anchor and walkbox.

this main hitbox can be supplemented by per frame hitboxes
- main
- attack
- special1
- special2

this model assumes that  center mass and walkbox are the same.

# arachine 

new boss arachine is an exception.

new rules

if a boss walkbox is present then
- it will be used as primary walkbox. 
- if a boss hitbox is also present, it will be demoted to main collision detection.

addtional per frame hitboxes can also supplement. 


## case examples

the up,down,left,right edges of the walkbox determine if the boss can move. (default behavior)

#### hitbox only

the hitbox serves as hitbox, walkbox and anchor. this is the default for type b0, b1, b2, and b3.


#### walkbox only

the walkbox serves as walkbox and anchor. there is no primary hitbox. secondary hitboxes (per frame) don't change the walkbox or the anchor. 

### hitbox and walkbox

hitbox serves as the primary hitbox
walkbox acts the walkbox and anchor


this anchor should be at the same position in every frame to prevent incoherent movements.