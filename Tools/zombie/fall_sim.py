"""
LAST EXIT - how the zombies' body (physics_body.py) falls: the same capsules, joints and muscles in MuJoCo (pip install mujoco),
drawn with preview.py. Where the numbers in LEZombieBody.cpp come from. fall_sim.py <skeleton.json> <zombie.npz> <z_body.json> <out.png>
"""
import json,sys,numpy as np,mujoco,cv2
sys.path.insert(0,__file__.rsplit('/',1)[0])
import preview as pv
from rig import unpack
from clips import CLIPS
B=json.load(open(sys.argv[3])); rows={r['bone']:r for r in B['bodies']}; order=[r['bone'] for r in B['bodies']]
S=np.diag([1.,-1.,1.]); rig=pv.rig; SC=.9
at={b:np.array(rows[b].get('at',rows[b]['center'])) for b in order}; at['Hips']=np.array(rig.pos[rig.idx['Hips']])*[100,-100,100]
J={b:np.stack([rows[b]['child_x'],rows[b]['child_y'],np.cross(rows[b]['child_x'],rows[b]['child_y'])],1) for b in order[1:]}
Pm={b:np.stack([rows[b]['parent_x'],rows[b]['parent_y'],np.cross(rows[b]['parent_x'],rows[b]['parent_y'])],1) for b in order[1:]}
R0={b:Pm[b]@J[b].T for b in order[1:]}
def quat(R):
    q=np.zeros(4); mujoco.mju_mat2Quat(q,np.asarray(R,float).flatten()); return q
def xml():
    def body(b):
        r=rows[b]; par=r['parent']; p=(at[b]-(at[par] if par else 0))/100*SC
        s='<body name="%s" pos="%g %g %g"%s>'%((b,)+tuple(p if par else (0,0,1))+((' quat="%g %g %g %g"'%tuple(quat(R0[b]))) if par else '',))
        if par:
            for k,ax,l in(('z',2,0),('y',1,1),('x',0,2)):
                a=J[b][:,ax]; s+='<joint name="%s_%s" type="hinge" axis="%g %g %g" range="%g %g" limited="true" damping="0.02" armature="0.002"/>'%(b,k,*a,-r['limits'][l],r['limits'][l])
        else: s+='<freejoint name="root"/>'
        c=(np.array(r['center'])-at[b])/100*SC; d=np.array(r['axis'])*r['length']/200*SC
        s+='<geom name="g_%s" type="capsule" fromto="%g %g %g %g %g %g" size="%g" mass="%g"/>'%(b,*(c-d),*(c+d),r['radius']/100*SC,r['mass'])
        for k in order:
            if rows[k]['parent']==b: s+=body(k)
        return s+'</body>'
    pairs=''.join('<pair geom1="g_%s" geom2="g_%s"/>'%tuple(p) for p in B['touch'])
    return '<mujoco><compiler angle="degree"/><option timestep="0.001" integrator="implicitfast"/><default><geom contype="0" conaffinity="1" friction="0.8 0.02 0.002" condim="4"/></default><worldbody><geom name="floor" type="plane" size="20 20 1" contype="1" conaffinity="0"/>'+body('Hips')+'</worldbody><contact>'+pairs+'</contact></mujoco>'
m=mujoco.MjModel.from_xml_string(xml()); d=mujoco.MjData(m)
bid={b:m.body(b).id for b in order}; qadr={b:[m.joint(b+'_'+k).qposadr[0] for k in 'zyx'] for b in order[1:]}; vadr={b:[m.joint(b+'_'+k).dofadr[0] for k in 'zyx'] for b in order[1:]}
def euler(M): # M = Rz Ry Rx
    y=np.arcsin(np.clip(-M[2,0],-1,1)); return np.array([np.arctan2(M[1,0],M[0,0]),y,np.arctan2(M[2,1],M[2,2])])
def rot(D,b): return S@D[rig.idx[b]]@S
def angles(D):
    return {b:euler(J[b].T@R0[b].T@(rot(D,rows[b]['parent']).T@rot(D,b))@J[b]) for b in order[1:]}
def pose_at(clip,t):
    A,info=CLIPS[clip]; f=min(max(t,0)*30,len(A)-1); return rig.solve(unpack(A[int(f)]))
IE={}
for b in order[1:]:
    I=m.body_inertia[bid[b]].mean(); K=m.body_inertia[bid[rows[b]['parent']]].mean(); IE[b]=I*K/(I+K)
GROUP={b:('trunk' if b in('Spine','Spine2') else 'head' if b in('Neck','Head') else b[0]+('arm' if 'Arm' in b or 'Hand' in b else 'leg')) for b in order[1:]}
def run(start,t0,vel,fall,fall0,muscle,hits,T=1.6,push=None,times=(0,.1,.2,.3,.45,.6,.8,1.0,1.3,1.6),view='side',damp=30):
    """muscle(group,t)->spring S; hits: list (t,bone,point offset ue cm in body frame from centre, impulse ue kg cm/s)"""
    D,X=pose_at(start,t0); mujoco.mj_resetData(m,d)
    a=angles(D); d.qpos[0:3]=S@X[rig.idx['Hips']]*SC; d.qpos[3:7]=quat(rot(D,'Hips'))
    for b in order[1:]: d.qpos[qadr[b]]=a[b]
    mujoco.mj_forward(m,d)
    lo=min(d.geom_xpos[g][2]-m.geom_size[g][0]-abs(d.geom_xmat[g].reshape(3,3)[2,2])*m.geom_size[g][1] for g in range(1,m.ngeom)); d.qpos[2]-=lo-.002
    d.qvel[0:3]=np.array(vel)/100
    if push is not None:
        d.qvel[0:3]+=np.array(push)/100
    frames=[]; ti=0; tgt=a; hits=list(hits); log=[]
    for step in range(int(T*1000)+1):
        t=step*.001
        if ti<len(times) and t>=times[ti]-1e-9:
            Dn=np.zeros_like(D); Xn=np.zeros_like(X)
            R={b:S@d.xmat[bid[b]].reshape(3,3)@S for b in order}; Pp={b:S@d.xpos[bid[b]]/SC for b in order}
            Dl,_=pose_at(fall if t>0 else start,fall0+t if t>0 else t0)
            for i,n in enumerate(rig.names):
                p=rig.parent[i]
                if n in R: Dn[i]=R[n]; Xn[i]=Pp[n]
                else:
                    Dn[i]=Dn[p]; Xn[i]=Xn[p]+Dn[p]@(rig.pos[i]-rig.pos[p])
            im=pv.draw(Dn,Xn-np.array([Xn[0][0]*(view!='side') ,Xn[0][1]*(view=='side'),0]) if False else Xn,view,300,78); cv2.putText(im,'%.2f'%t,(6,16),0,.5,(255,255,255),1); frames.append(im); ti+=1
        while hits and t>=hits[0][0]:
            _,b,off,imp=hits.pop(0); g=m.geom('g_'+b).id; p=d.geom_xpos[g]+d.xmat[bid[b]].reshape(3,3)@(np.array(off)/100*SC)
            jac=np.zeros((3,m.nv)); mujoco.mj_jac(m,d,jac,None,p,bid[b]); M=np.zeros((m.nv,m.nv)); mujoco.mj_fullM(m,M,d.qM) if False else mujoco.mj_fullM(m,d,M)
            d.qvel[:]+=np.linalg.solve(M,jac.T@(np.array(imp)/100))
        if step%16==0: tgt=angles(pose_at(fall,fall0+t)[0])
        d.qfrc_applied[:]=0
        for b in order[1:]:
            s=muscle(GROUP[b],t); k=1.5*s*IE[b]; c=1.5*damp*np.sqrt(max(s,12)/600)*IE[b]
            q=d.qpos[qadr[b]]; w=d.qvel[vadr[b]]; d.qfrc_applied[vadr[b]]=k*(tgt[b]-q)-c*w
        mujoco.mj_step(m,d)
        if step%200==0: log.append(np.round(d.xpos[bid['Hips']]*100).astype(int).tolist())
    return np.hstack(frames),log
rows_=[]
def mus(start,half,rest,**g):
    return lambda G,t: rest+(start*g.get(G,1)-rest)*(.5**(t/half)) if start*g.get(G,1)>rest else rest
# zombie walks along +Y, shot from the front: direction -Y
for name,a in {
 'chest':dict(fall='A_Z_Fall_Chest',fall0=0,muscle=mus(3000,.16,60),hits=[(0,'Spine2',(4,12,4),(0,-5000,300))],push=(0,-90,0)),
 'head dead':dict(fall='A_Z_Fall_Head',fall0=0,muscle=mus(1200,.05,12),hits=[(0,'Head',(0,9,4),(0,-2600,200))],push=(0,-35,0)),
 'belly':dict(fall='A_Z_Fall_Gut',fall0=0,muscle=mus(3000,.2,60),hits=[(0,'Spine',(0,12,0),(0,-4500,0))],push=(0,-30,0)),
 'legL':dict(fall='A_Z_Fall_LegL',fall0=0,muscle=mus(3000,.18,60,Lleg=.03),hits=[(0,'LeftLeg',(0,6,6),(0,-3000,0))],push=(20,-10,0)),
 'shoulderL':dict(fall='A_Z_Fall_ShoulderL',fall0=0,muscle=mus(3000,.18,60),hits=[(0,'Spine2',(17,12,8),(0,-6000,0))],push=(0,-70,0)),
 'back':dict(fall='A_Z_Fall_Spine',fall0=0,muscle=mus(3000,.18,60),hits=[(0,'Spine2',(0,-14,0),(0,5000,0))],push=(0,70,0)),
}.items():
    im,log=run('A_Z_Walk_C',.4,(0,71,0),**a); cv2.putText(im,name,(60,18),0,.6,(80,220,255),1); rows_.append(im); print(name,log)
cv2.imwrite(sys.argv[4],np.vstack(rows_))
