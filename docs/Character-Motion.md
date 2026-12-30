# Hair, tails and cloth

Open **Setup → Graphics → Character details** on Vulkan or Rend2. **Hair motion** controls long hair. **Tails** and **Cloth** can each be switched on or off. All three start enabled and apply to characters with an authored motion profile.

The Hollow Ichigo reference model (`model ichigo_hollow_st/default`) has three long sections of hair that rest down the back, swing opposite a strafe and lift and settle during a jump and landing. Only the loose pants use cloth movement. The mask, horns and jaw stay visible in the live portrait.

Alien MKX tucks its 20-joint tail during rolls and flips, releases it on landing and folds it away from solid map walls as the character backs up. Ichigo Blood Chains uses nine cloth chains across four lower coat panels, the upper jacket and both sleeves. The stock howler, rancor, and tauntaun also have tail profiles.

## Adding motion to a model

Put `st_motion.cfg` beside the character's `model.glm` in its PK3. Start with `ST_MOTION 1`. Add one line per hair section, tail or cloth panel, listing exact skeleton bone names from the anchored end outward.

```text
ST_MOTION 1
hair mane_center_0 mane_center_1 mane_center_2 mane_center_3 mane_center_4
cloth skirt_l_0 skirt_l_1 skirt_l_2 skirt_l_3
cloth skirt_r_0 skirt_r_1 skirt_r_2 skirt_r_3
```

Each bone must be a direct child of the previous bone in its chain. Use separate bones for each panel. The first pivot stays attached to the character, and the last pivot defines the tip. An unweighted end bone can define the last segment. Weight the visible geometry to the chain in the model before export. Each model supports up to 12 chains of 2–32 bones each. A line beginning with `#` is a comment.

For long hair, pin the scalp to the head and fit the lower locks to the animated back in standing and crouching poses. Paint gradual weights along each length and repeat on each LOD. The renderer uses that moving rest shape to limit forward swing. A separate render surface for the long section lets `hide <surface>` in `st_portrait.cfg` frame the face and crown.

For an acrobatic tail, keep the Jedi Academy animation names and frame ranges in the `animation.cfg` next to the GLA used by the model. The renderer reads the lower-body animation and folds the chain toward the character's local up direction. Tail contact uses solid world geometry. The Alien MKX, Ichigo Blood Chains, and Hollow Ichigo reference ZIPs include editable Blender examples and authoring notes.

The player's regular animation controls hit detection and saber attachments. To compare movement with the authored rest poses, set `r_stHairMotion 0` for hair or `r_stModelMotion 0` for tails and cloth. The defaults are `r_stHairMotion 1` and `r_stModelMotion 3`.
