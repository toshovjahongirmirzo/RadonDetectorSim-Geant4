// Revision analysis: same materials and layer stack as the published code, new scoring.
// usage: revsim particle value nEvents stem list seed [cut_mm] [mode] [gap_mm] [theta_deg] [cr39step_um]
//   value: alpha kinetic energy (MeV) or beam momentum (GeV/c)
//   mode : normal | iso (point source, forward hemisphere) | volume (uniform in 50x50xgap air slab, 4pi)
#include "G4RunManager.hh"
#include "G4VUserDetectorConstruction.hh"
#include "G4VUserPrimaryGeneratorAction.hh"
#include "G4UserEventAction.hh"
#include "G4UserSteppingAction.hh"
#include "G4PhysListFactory.hh"
#include "G4VModularPhysicsList.hh"
#include "G4StepLimiterPhysics.hh"
#include "G4UserLimits.hh"
#include "G4NistManager.hh"
#include "G4Box.hh"
#include "G4LogicalVolume.hh"
#include "G4PVPlacement.hh"
#include "G4ParticleGun.hh"
#include "G4ParticleTable.hh"
#include "G4EmCalculator.hh"
#include "G4Event.hh"
#include "G4Step.hh"
#include "G4Track.hh"
#include "G4VProcess.hh"
#include "G4SystemOfUnits.hh"
#include "G4PhysicalConstants.hh"
#include "G4Version.hh"
#include "Randomize.hh"
#include <fstream>
#include <cmath>
#include <string>

static const double ZW = -9.0*cm;   // front face of window, as published
struct Cfg { std::string part, stem, list, mode="normal"; double val, cut=0.7, gap=5, theta=0, step=0; long n, seed; } C;

struct Det : G4VUserDetectorConstruction {
  G4VPhysicalVolume* Construct() override {
    auto* n = G4NistManager::Instance();
    auto el=[&](const char* s){return n->FindOrBuildElement(s);};
    auto* zns=new G4Material("ZnS_Ag",4.09*g/cm3,2); zns->AddElement(el("Zn"),0.6710); zns->AddElement(el("S"),0.3290);
    auto* cr=new G4Material("CR39",1.32*g/cm3,3); cr->AddElement(el("C"),12); cr->AddElement(el("H"),18); cr->AddElement(el("O"),7);
    auto* ac=new G4Material("Acrylic",1.19*g/cm3,3); ac->AddElement(el("C"),5); ac->AddElement(el("H"),8); ac->AddElement(el("O"),2);
    auto* sw=new G4Box("World",10*cm,10*cm,10*cm);
    auto* lw=new G4LogicalVolume(sw,n->FindOrBuildMaterial("G4_AIR"),"World");
    auto* pw=new G4PVPlacement(nullptr,{},lw,"World",nullptr,false,0);
    double z=ZW;
    auto add=[&](const char* nm,G4Material* m,double t){
      auto* s=new G4Box(nm,25*mm,25*mm,t/2); auto* l=new G4LogicalVolume(s,m,nm);
      new G4PVPlacement(nullptr,{0,0,z+t/2},l,nm,lw,false,0); z+=t; return l; };
    add("EntranceWindow",n->FindOrBuildMaterial("G4_MYLAR"),2*um);
    add("PIPS_DeadLayer",n->FindOrBuildMaterial("G4_Si"),50*nm);
    add("PIPS_Active",n->FindOrBuildMaterial("G4_Si"),300*um);
    add("ZnSAg",zns,0.5*mm);
    add("LightGuide",ac,1*mm);
    auto* l=add("CR39",cr,1*mm);
    if(C.step>0) l->SetUserLimits(new G4UserLimits(C.step*um));
    return pw;
  }
};

struct Gen : G4VUserPrimaryGeneratorAction {
  G4ParticleGun gun{1};
  void GeneratePrimaries(G4Event* e) override {
    auto* p=G4ParticleTable::GetParticleTable()->FindParticle(C.part);
    gun.SetParticleDefinition(p);
    if(C.part=="alpha") gun.SetParticleEnergy(C.val*MeV); else gun.SetParticleMomentum(C.val*GeV);
    G4ThreeVector pos(0,0,ZW-C.gap*mm), dir(std::sin(C.theta*deg),0,std::cos(C.theta*deg));
    if(C.mode!="normal"){
      double ct = C.mode=="iso" ? G4UniformRand() : 2*G4UniformRand()-1, ph=twopi*G4UniformRand(), st=std::sqrt(1-ct*ct);
      dir.set(st*std::cos(ph),st*std::sin(ph),ct);
      if(C.mode=="volume") pos.set((G4UniformRand()-0.5)*50*mm,(G4UniformRand()-0.5)*50*mm,ZW-G4UniformRand()*C.gap*mm);
    }
    gun.SetParticlePosition(pos); gun.SetParticleMomentumDirection(dir);
    gun.GeneratePrimaryVertex(e);
  }
};

static bool isInel(const G4VProcess* p){ if(!p) return false; auto& n=p->GetProcessName();
  return n.find("Inelastic")!=std::string::npos || n.find("Nuclear")!=std::string::npos; }
static bool isNuc(const G4VProcess* p){ if(!p) return false; auto& n=p->GetProcessName();
  return isInel(p) || n=="hadElastic" || n=="CoulombScat" || n.find("Capture")!=std::string::npos; }

// origin of a CR-39 track by creation vertex
enum {O_PIPS=0,O_ZNS,O_GUIDE,O_CR39,O_UP,NORIG};
static const double THR[3]={3,5,10};
struct Ev {
  double pips,zns,pPrim,pEM,pHeavy; bool inelA,elA,inelOther,inelZ; double hP,hZ,hO;
  unsigned cr[3][3][2]; // [LET definition][threshold][0=any depth,1=within 10 um of a face] -> origin bitmask
  bool mimicOld; std::string leak;
};
static Ev E;
struct Tot { long n=0,inel=0,el=0,hit=0,inelMimic=0,win=0,winCat[7]={0},winBorn[3]={0},winZns=0,narrow[3]={0},narrowZns[3]={0},alphaLeak=0;
  long cr[3][3][2][NORIG]={{{{0}}}}, crAny[3][3][2]={{{0}}}; double sum=0,sum2=0; long npk=0; long hist[200]={0}; } T;
static std::ofstream fwin, fleak;

struct Step : G4UserSteppingAction {
  G4EmCalculator calc; G4Material* crm=nullptr;
  void UserSteppingAction(const G4Step* s) override {
    auto* pv=s->GetPreStepPoint()->GetPhysicalVolume(); if(!pv) return;
    const auto& v=pv->GetName(); if(v=="World") return;
    auto* t=s->GetTrack(); double ed=s->GetTotalEnergyDeposit()/MeV;
    auto* post=s->GetPostStepPoint()->GetProcessDefinedStep();
    auto* def=t->GetParticleDefinition(); int id=std::abs(def->GetPDGEncoding());
    if(v=="PIPS_Active"){
      E.pips+=ed;
      if(isInel(post)) E.inelA=true;
      if(post && post->GetProcessName()=="hadElastic") E.elA=true;
      if(t->GetParentID()==0) E.pPrim+=ed; else if(id==11||id==22) E.pEM+=ed; else E.pHeavy+=ed;
    } else if(isInel(post)){ if(v=="ZnSAg") E.inelZ=true; else E.inelOther=true; }
    auto* cr=t->GetCreatorProcess();
    auto* vv=t->GetLogicalVolumeAtVertex();
    std::string vn = vv? std::string(vv->GetName()) : "";
    if(v=="PIPS_Active" && t->GetParentID()>0 && id!=11 && id!=22){
      if(vn=="PIPS_Active"||vn=="PIPS_DeadLayer") E.hP+=ed; else if(vn=="ZnSAg") E.hZ+=ed; else E.hO+=ed; }
    if(v=="ZnSAg"){
      E.zns+=ed;
      if(C.part=="alpha" && ed>0 && E.leak.size()<600)
        E.leak += std::string(def->GetParticleName())+"|"+(cr?std::string(cr->GetProcessName()):"primary")+"|"+vn+"|"+std::to_string(ed)+";";
    }
    if(v=="CR39" && ed>0 && def->GetPDGCharge()!=0){
      double L=s->GetStepLength(); if(L<10*nm) return;
      if(!crm) crm=G4Material::GetMaterial("CR39");
      double ke=0.5*(s->GetPreStepPoint()->GetKineticEnergy()+s->GetPostStepPoint()->GetKineticEnergy());
      double let[3]; let[0]=(ed*MeV/L)/(keV/um);
      if(id==11) { let[1]=calc.ComputeElectronicDEDX(ke,def,crm)/(keV/um); }
      else let[1]=calc.ComputeElectronicDEDX(ke,def,crm)/(keV/um);
      if(let[1] < 0.5) let[2]=let[1]; else let[2]=calc.ComputeElectronicDEDX(ke,def,crm,200*eV)/(keV/um);
      int org=-1;
      if(t->GetParentID()>0 && isNuc(cr)){
        if(vn=="PIPS_Active"||vn=="PIPS_DeadLayer") org=O_PIPS; else if(vn=="ZnSAg") org=O_ZNS;
        else if(vn=="LightGuide") org=O_GUIDE; else if(vn=="CR39") org=O_CR39; else org=O_UP;
      }
      if(org<0) return;               // primaries and electromagnetic secondaries are not nuclear mimics
      double zc=ZW+2*um+50*nm+300*um+0.5*mm+1*mm;   // CR-39 front face
      double z1=s->GetPreStepPoint()->GetPosition().z()-zc, z2=s->GetPostStepPoint()->GetPosition().z()-zc;
      bool surf = std::min(z1,z2)<10*um || std::max(z1,z2)>1*mm-10*um;
      for(int d=0;d<3;d++) for(int h=0;h<3;h++) if(let[d]>=THR[h]){ E.cr[d][h][0]|=1u<<org; if(surf) E.cr[d][h][1]|=1u<<org; }
      // published definition: E/L >= 5 keV/um, secondary born in PIPS_Active from an inelastic process
      if(vn=="PIPS_Active" && isInel(cr) && let[0]>=5) E.mimicOld=true;
    }
  }
};

struct Evt : G4UserEventAction {
  void BeginOfEventAction(const G4Event*) override { E=Ev(); }
  void EndOfEventAction(const G4Event* e) override {
    T.n++;
    if(E.inelA){T.inel++; if(E.mimicOld) T.inelMimic++;}
    if(E.elA) T.el++;
    if(E.pips>0.05) T.hit++;
    if(E.pips>0){ int b=int(E.pips/0.05); if(b<200) T.hist[b]++; }
    bool win = E.pips>=4.7 && E.pips<=7.3;
    if(C.part=="alpha"){
      if(E.zns>0){T.alphaLeak++; fleak<<e->GetEventID()<<","<<E.pips<<","<<E.zns<<","<<E.inelA<<","<<E.elA<<","<<E.leak<<"\n";}
    } else {
      const double pk[3]={4.810,5.367,7.166};
      for(int i=0;i<3;i++) if(std::abs(E.pips-pk[i])<=0.12){T.narrow[i]++; if(E.zns>0.05) T.narrowZns[i]++;}
      if(win){
        T.win++; if(E.zns>0.05) T.winZns++;
        int c; if(E.inelA) c=0; else if(E.inelZ) c=1; else if(E.inelOther) c=2; else if(E.elA) c=3;
        else if(E.pHeavy>=E.pEM && E.pHeavy>=E.pPrim) c=4; else if(E.pEM>=E.pPrim) c=5; else c=6;
        if(E.hP+E.hZ+E.hO>0){ int b=(E.hZ>=E.hP&&E.hZ>=E.hO)?1:(E.hP>=E.hO?0:2); T.winBorn[b]++; }
        T.winCat[c]++;
        fwin<<e->GetEventID()<<","<<E.pips<<","<<E.zns<<","<<E.inelA<<","<<E.inelOther<<","<<E.elA<<","<<E.pPrim<<","<<E.pEM<<","<<E.pHeavy<<","<<c<<","<<E.inelZ<<","<<E.hP<<","<<E.hZ<<","<<E.hO<<"\n";
      }
      for(int d=0;d<3;d++) for(int h=0;h<3;h++) for(int s=0;s<2;s++) if(E.cr[d][h][s]){
        T.crAny[d][h][s]++; for(int o=0;o<NORIG;o++) if(E.cr[d][h][s]&(1u<<o)) T.cr[d][h][s][o]++; }
    }
  }
};

int main(int argc,char** argv){
  if(argc<7){G4cerr<<"need: particle value n stem list seed"<<G4endl;return 1;}
  C.part=argv[1]; C.val=atof(argv[2]); C.n=atol(argv[3]); C.stem=argv[4]; C.list=argv[5]; C.seed=atol(argv[6]);
  if(argc>7)C.cut=atof(argv[7]); if(argc>8)C.mode=argv[8]; if(argc>9)C.gap=atof(argv[9]); if(argc>10)C.theta=atof(argv[10]); if(argc>11)C.step=atof(argv[11]);
  G4Random::setTheSeed(C.seed);
  auto* rm=new G4RunManager; rm->SetUserInitialization(new Det);
  G4PhysListFactory f; auto* pl=f.GetReferencePhysList(C.list); if(!pl) return 2;
  if(C.step>0) pl->RegisterPhysics(new G4StepLimiterPhysics);
  pl->SetDefaultCutValue(C.cut*mm); pl->SetVerboseLevel(0);
  rm->SetUserInitialization(pl);
  rm->SetUserAction(new Gen); rm->SetUserAction(new Evt); rm->SetUserAction(new Step);
  rm->Initialize();
  if(C.part=="alpha") fleak.open(C.stem+"_leak.csv"); else { fwin.open(C.stem+"_window.csv"); fwin<<"event,pips_MeV,zns_MeV,inelActive,inelElsewhere,elasticActive,primary,EM,heavy,category,inelZnS,heavyBornPIPS,heavyBornZnS,heavyBornOther\n"; }
  rm->BeamOn(C.n);
  std::ofstream j(C.stem+".json");
  j<<"{\"particle\":\""<<C.part<<"\",\"value\":"<<C.val<<",\"list\":\""<<C.list<<"\",\"seed\":"<<C.seed<<",\"cut\":"<<C.cut<<",\"mode\":\""<<C.mode<<"\",\"gap\":"<<C.gap<<",\"theta\":"<<C.theta<<",\"step\":"<<C.step
   <<",\"g4\":"<<G4VERSION_NUMBER<<",\"n\":"<<T.n<<",\"inel\":"<<T.inel<<",\"el\":"<<T.el<<",\"hit\":"<<T.hit<<",\"inelMimic\":"<<T.inelMimic<<",\"win\":"<<T.win<<",\"winZns\":"<<T.winZns<<",\"alphaLeak\":"<<T.alphaLeak;
  auto arr=[&](const char* k,long* a,int m){ j<<",\""<<k<<"\":["; for(int i=0;i<m;i++) j<<(i?",":"")<<a[i]; j<<"]"; };
  arr("winCat",T.winCat,7); arr("winBorn",T.winBorn,3); arr("narrow",T.narrow,3); arr("narrowZns",T.narrowZns,3); arr("hist",T.hist,200);
  arr("crAny",&T.crAny[0][0][0],18); arr("cr",&T.cr[0][0][0][0],90);
  j<<"}\n";
  delete rm; return 0;
}
