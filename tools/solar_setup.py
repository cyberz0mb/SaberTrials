"""Expose the optional Solar shadow backend through the existing native Setup."""
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[1] / "development-source/setup"


def source_block(file, start, end):
    text = (SOURCE / file).read_text(encoding="utf-8")
    return text[text.index(start):text.index(end, text.index(start))].rstrip()


def change(path, replacements):
    original = path.read_text(encoding="utf-8")
    text = original
    for before, after in replacements:
        if after in text:
            continue
        if text.count(before) != 1:
            raise ValueError(f"Unexpected Setup source in {path.name}: {before}")
        text = text.replace(before, after, 1)
    if text != original:
        path.write_text(text, encoding="utf-8", newline="\n")


def stage_engine(tree):
    client = tree / "codemp/client"
    stage_sections(tree)
    change(client / "cl_st_lighting.inc", [
        ('!Q_stricmp(Cvar_VariableString("st_activeRenderer"),"rd-vulkan")',
         'setupSections::vulkanSettings(Cvar_VariableString("st_activeRenderer"))'),
    ])
    change(client / "cl_st_section_policy.inc", [
        ('return SS_Get("cl_renderer")=="rd-vulkan";',
         'return setupSections::vulkanSettings(SS_Get("cl_renderer").c_str());'),
    ])
    change(client / "st_lighting_policy.h", [
        ('if (!std::strcmp(name,"rd-vulkan")) return Vulkan;',
         'if (!std::strcmp(name,"rd-vulkan") || !std::strcmp(name,"rd-solar")) return Vulkan;'),
    ])
    change(client / "st_setup_core.h", [
        ('&&it->second!="rd-vulkan")return false;', '&&it->second!="rd-vulkan"&&it->second!="rd-solar")return false;'),
    ])
    change(client / "cl_st_setup.inc", [
        ('if(s.dependency==6&&SS_Get("cl_renderer")!="rd-rend2"&&SS_Get("cl_renderer")!="rd-vulkan")',
         'if(s.dependency==6&&SS_Get("cl_renderer")!="rd-rend2"&&!SS_VulkanDraft())'),
        ('if(s.dependency==7&&SS_Get("cl_renderer")!="rd-vulkan")',
         'if(s.dependency==7&&!SS_VulkanDraft())'),
        ('stc::get(draft.value.vars,std::string("cl_renderer"))=="rd-vulkan"',
         'setupSections::vulkanSettings(stc::get(draft.value.vars,std::string("cl_renderer")).c_str())'),
        ('if(!valid){error=std::string(s.label)', '''if(!Q_stricmp(s.name,"cl_renderer") && value=="rd-solar") {
   if(!Cvar_VariableIntegerValue("st_solarAvailable")) { error="The Solar renderer is unavailable.";return false; }
   valid=true;
  }
  if(!valid){error=std::string(s.label)'''),
    ])


def stage_sections(tree):
    path = tree / "codemp/ui/st_setup_sections.h"
    change(path, [
        ('inline bool supports(', source_block(path.name, 'inline bool vulkanSettings(', 'inline bool supports(') +
         '\ninline bool supports('),
        ('const bool vk = !std::strcmp(renderer,"rd-vulkan"),', 'const bool vk = vulkanSettings(renderer),'),
    ])


def stage_ui(tree):
    ui = tree / "codemp/ui"
    stage_sections(tree)
    nav = ui / "ui_st_section_nav.inc"
    change(nav, [
        ('static const char *const rendererValues[]={"rd-vulkan","rd-rend2","rd-vanilla"};\n'
         'static const char *const rendererLabels[]={"Vulkan","Rend2","Vanilla"};',
         source_block(nav.name, 'struct RendererChoice ', 'static Page selected')),
        ('b<3;++b) if (!strcmp(renderer,rendererValues[b]))', 'b<rendererCount();++b) if (!strcmp(renderer,renderers[b].value))'),
        ('if (!(up||down||left||right)) return false;',
         source_block(nav.name, 'if (!(up||down||left||right))', '    if ((ssui.focus==lightingAutoButton')),
    ])
    draw = ui / "ui_st_section_draw.inc"
    text = draw.read_text(encoding="utf-8")
    start, end = 'static void rendererChoice()', 'static bool sectionAvailable('
    change(draw, [(text[text.index(start):text.index(end)].rstrip(), source_block(draw.name, start, end))])
    change(ui / "ui_st_section_actions.inc", [
        ('h.id<rendererButton+3)', 'h.id<rendererButton+rendererCount())'),
        ('rendererValues[h.id-rendererButton]', 'renderers[h.id-rendererButton].value'),
    ])
    change(ui / "ui_st_setup.inc", [
        ('if(!strcmp(setupNav::renderer,"rd-vulkan")){', 'if(setupSections::vulkanSettings(setupNav::renderer)){'),
        ('Q_strncpyz(out,ssSettings[i].choices,size);',
         '''Q_strncpyz(out,ssSettings[i].choices,size);
 if(!strcmp(ssSettings[i].name,"cl_renderer") && trap->Cvar_VariableValue("st_solarAvailable")>=1)
  Q_strcat(out,size,"|rd-solar=Solar");'''),
    ])
