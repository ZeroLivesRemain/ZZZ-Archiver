"""Builds datamine.json / nap.json for game version 3.4 from the field mapping worked out from a 3.4 login capture
(see analysis notes). Only the messages the Archiver reads are included; in-session sync is left off."""
import json
dm=json.load(open('/home/claude/zzz-archiver/assets/datamine.json'))
dm.update({
 'cmdPlayerGetTokenScRsp':1290,'cmdGetEquipDataScRsp':1336,'cmdGetWeaponDataScRsp':5358,'cmdGetAvatarDataScRsp':3943,
 'agentData':{'agents':15},
 'agentInfo':{'id':13,'level':9,'promotion':5,'weaponUid':11,'mindscape':4,'skills':7,'dressed_equips':10},
 'agentSkill':{'skill_type':4,'level':13},
 'agentEquip':{'uid':1,'slot':8},
 'equipData':{'discs':8},
 'discInfo':{'uid':9,'id':3,'level':4,'mainStat':15,'subStats':10},
 'discStat':{'key':14,'base_value':15,'add_value':6},
 'weaponData':{'weapons':12},
 'weaponInfo':{'id':8,'uid':10,'level':11,'phase':12,'modification':14},
})
def F(n,t='uint32',x=None,rep=False):
    native=t in('uint32','int32','uint64','int64','bool','string','bytes')
    return {'number':n,'name':f'f{n}','type':t,'repeated':rep,'is_native_type':native,'is_enum':False,'xor_value':x if x is not None else 0}
nap=[
 {'name':'PlayerGetTokenScRsp_34','cmd_id':1290,'fields':[]},
 {'name':'GetEquipDataScRsp_34','cmd_id':1336,'fields':[F(8,'DiscInfo_34',rep=True)]},
 {'name':'DiscInfo_34','cmd_id':None,'fields':[F(9),F(3,x=12444),F(4,x=12619),F(15,'DiscStat_34'),F(10,'DiscStat_34',rep=True)]},
 {'name':'DiscStat_34','cmd_id':None,'fields':[F(14,x=12470),F(6,x=14808),F(15)]},
 {'name':'GetWeaponDataScRsp_34','cmd_id':5358,'fields':[F(12,'WeaponInfo_34',rep=True)]},
 {'name':'WeaponInfo_34','cmd_id':None,'fields':[F(8,x=13443),F(10),F(11,x=9472),F(12,x=9712),F(14,x=10671)]},
 {'name':'GetAvatarDataScRsp_34','cmd_id':3943,'fields':[F(15,'AvatarInfo_34',rep=True)]},
 {'name':'AvatarInfo_34','cmd_id':None,'fields':[F(13,x=3580),F(9,x=12384),F(5,x=6077),F(11,x=8300),F(4,x=5852),F(7,'AvatarSkill_34',rep=True),F(10,'DressedEquip_34',rep=True)]},
 {'name':'AvatarSkill_34','cmd_id':None,'fields':[F(4,x=3808),F(13,x=4662)]},
 # In-session sync (command 3283, from a capture of locking and levelling discs): item block 2 holds changed discs in 10.
 # W-Engine / agent changes and removal lists weren't in the capture, so they're left out.
 {'name':'PlayerSyncScNotify_34','cmd_id':3283,'fields':[F(2,'ItemSync_34')]},
 {'name':'ItemSync_34','cmd_id':None,'fields':[F(10,'DiscInfo_34',rep=True)]},
 {'name':'DressedEquip_34','cmd_id':None,'fields':[F(1,x=5116),F(8,x=1215)]},
]
json.dump(dm,open('/home/claude/cap/out/datamine.json','w'),indent=1)
json.dump(nap,open('/home/claude/cap/out/nap.json','w'))
json.dump({'version':'3.4'},open('/home/claude/cap/out/manifest.json','w'))
print('written')
