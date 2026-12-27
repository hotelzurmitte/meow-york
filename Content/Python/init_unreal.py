"""Legt beim ersten Oeffnen des Projekts alle Texturen und Materialien an (Ordner /Game/Parcours).
Laeuft automatisch, sobald der Editor bereit ist. Neu bauen: Ordner Content/Parcours loeschen und Editor neu starten.
Schlaegt ein Teil fehl, laeuft das Spiel trotzdem: betroffene Flaechen bleiben einfarbig."""
import os
import traceback
import unreal

STAND = '1'
ZIEL = '/Game/Parcours'
QUELLE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), 'SourceArt')
MARKE = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()), 'Parcours', 'stand.txt')

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty
AUS = unreal.CustomMaterialOutputType


# ------------------------------------------------------------------ Texturen
def importiere(datei, name):
    pfad = ZIEL + '/' + name
    if EAL.does_asset_exist(pfad):
        return EAL.load_asset(pfad)
    auftrag = unreal.AssetImportTask()
    auftrag.set_editor_property('filename', os.path.join(QUELLE, datei))
    auftrag.set_editor_property('destination_path', ZIEL)
    auftrag.set_editor_property('destination_name', name)
    auftrag.set_editor_property('automated', True)
    auftrag.set_editor_property('replace_existing', True)
    auftrag.set_editor_property('save', True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([auftrag])
    textur = EAL.load_asset(pfad)
    if textur is None:
        raise RuntimeError('Import fehlgeschlagen: ' + datei)
    return textur


def texturen(name):
    farbe = importiere('T_%s_C.png' % name, 'T_%s_C' % name)
    normal = importiere('T_%s_N.png' % name, 'T_%s_N' % name)
    normal.set_editor_property('srgb', False)
    normal.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
    orm = importiere('T_%s_ORM.png' % name, 'T_%s_ORM' % name)
    orm.set_editor_property('srgb', False)
    orm.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_MASKS)
    for t in (normal, orm):
        EAL.save_loaded_asset(t)
    return farbe, normal, orm


# ------------------------------------------------------------------ Bausteine fuer Materialien
def neues_material(name):
    pfad = ZIEL + '/' + name
    if EAL.does_asset_exist(pfad):
        EAL.delete_asset(pfad)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, ZIEL, unreal.Material, unreal.MaterialFactoryNew())


def knoten(mat, klasse, x, y, **werte):
    k = MEL.create_material_expression(mat, klasse, x, y)
    for name, wert in werte.items():
        k.set_editor_property(name, wert)
    return k


def verbinde(von, nach, eingang='', ausgang=''):
    if not MEL.connect_material_expressions(von, ausgang, nach, eingang):
        raise RuntimeError('Verbindung fehlt: %s -> %s.%s' % (von.get_name(), nach.get_name(), eingang))


def ausgabe(von, eigenschaft, ausgang=''):
    if not MEL.connect_material_property(von, ausgang, eigenschaft):
        raise RuntimeError('Ausgabe fehlt: %s' % eigenschaft)


def hlsl(mat, x, y, typ, code, eingaenge):
    k = knoten(mat, unreal.MaterialExpressionCustom, x, y, code=code, output_type=typ)
    liste = []
    for name in eingaenge:
        e = unreal.CustomInput()
        e.set_editor_property('input_name', name)
        liste.append(e)
    k.set_editor_property('inputs', liste)
    for name, quelle in eingaenge.items():
        verbinde(quelle, k, name)
    return k


def zahl(mat, x, y, name, wert):
    return knoten(mat, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=wert)


def farbe(mat, x, y, name, wert):
    return knoten(mat, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(*wert))


def rauschen(mat, x, y, groesse, stufen):
    # Prozedurales Rauschen in Weltkoordinaten: ohne angeschlossene Position nimmt der Knoten die Weltposition
    return knoten(mat, unreal.MaterialExpressionNoise, x, y, scale=groesse, levels=stufen, output_min=0.0, output_max=1.0, turbulence=False)


def fertig(mat):
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)


# ------------------------------------------------------------------ Beton und Lack
UV = '''float3 A = abs(N);
float2 UV = (A.z > 0.6 ? P.xy : (A.x > 0.6 ? float2(P.y, -P.z) : float2(P.x, -P.z))) / Kachel;
'''


def flaeche(name, texturname, kachel, beton):
    c, n, orm = texturen(texturname)
    m = neues_material(name)
    m.set_editor_property('tangent_space_normal', False)
    welt = knoten(m, unreal.MaterialExpressionWorldPosition, -1800, -200)
    P = knoten(m, unreal.MaterialExpressionTruncateLWC, -1600, -200)
    verbinde(welt, P)
    N = knoten(m, unreal.MaterialExpressionVertexNormalWS, -1600, -50)
    S = unreal.MaterialSamplerType
    TC = knoten(m, unreal.MaterialExpressionTextureObject, -1600, 100, texture=c, sampler_type=S.SAMPLERTYPE_COLOR)
    TN = knoten(m, unreal.MaterialExpressionTextureObject, -1600, 300, texture=n, sampler_type=S.SAMPLERTYPE_NORMAL)
    TO = knoten(m, unreal.MaterialExpressionTextureObject, -1600, 500, texture=orm, sampler_type=S.SAMPLERTYPE_MASKS)
    kach = zahl(m, -1600, 700, 'Kachel', kachel)
    ton = farbe(m, -1600, 800, 'Color', (1, 1, 1, 1))
    nass = zahl(m, -1600, 1000, 'Naesse', 0.0)
    schmutz = zahl(m, -1600, 1100, 'Schmutz', 1.0 if beton else 0.0)
    gross = rauschen(m, -1600, 1200, 0.0035, 4)
    fleck = rauschen(m, -1600, 1400, 0.021, 3)
    see = rauschen(m, -1600, 1600, 0.0062, 4)

    maske = hlsl(m, -1100, 700, AUS.CMOT_FLOAT3, UV + 'return Texture2DSample(Tex, TexSampler, UV).rgb;',
                 {'Tex': TO, 'P': P, 'N': N, 'Kachel': kach})
    pfuetze = hlsl(m, -800, 1000, AUS.CMOT_FLOAT1,
                   'return smoothstep(0.44, 0.52, See + (0.5 - ORM.r) * 0.06) * Naesse * step(0.6, N.z);',
                   {'See': see, 'ORM': maske, 'Naesse': nass, 'N': N})
    basis = hlsl(m, -500, 0, AUS.CMOT_FLOAT3, UV + '''float3 C = Texture2DSample(Tex, TexSampler, UV).rgb;
float Rost = saturate(ORM.b * 4.0);
C = lerp(C * Ton.rgb, C * 0.9, Rost);
C *= lerp(1.0, 0.72 + 0.52 * Gross, Schmutz);
C = lerp(C, C * float3(0.55, 0.48, 0.40), smoothstep(0.52, 0.74, Fleck) * 0.42 * Schmutz);
C *= lerp(1.0, 0.62 + 0.38 * smoothstep(0.0, 55.0, P.z + Fleck * 30.0), Schmutz * step(abs(N.z), 0.5));
return C * (1.0 - 0.55 * max(Pfuetze, 0.45 * Naesse * step(0.6, N.z)));''',
                 {'Tex': TC, 'P': P, 'N': N, 'Kachel': kach, 'Ton': ton, 'ORM': maske, 'Gross': gross, 'Fleck': fleck,
                  'Schmutz': schmutz, 'Pfuetze': pfuetze, 'Naesse': nass})
    normale = hlsl(m, -500, 300, AUS.CMOT_FLOAT3, UV + '''float2 R = Texture2DSample(Tex, TexSampler, UV).xy * 2.0 - 1.0;
R *= 1.2 * (1.0 - Pfuetze);
float3 T = A.z > 0.6 ? float3(1, 0, 0) : (A.x > 0.6 ? float3(0, 1, 0) : float3(1, 0, 0));
float3 B = A.z > 0.6 ? float3(0, 1, 0) : float3(0, 0, -1);
return normalize(T * R.x + B * R.y + N * sqrt(saturate(1.0 - dot(R, R)) + 0.001));''',
                   {'Tex': TN, 'P': P, 'N': N, 'Kachel': kach, 'Pfuetze': pfuetze})
    rau = hlsl(m, -500, 600, AUS.CMOT_FLOAT1,
               'float R = ORM.g + (Fleck - 0.5) * 0.2 * Schmutz; R *= lerp(1.0, 0.62, Naesse * step(0.6, N.z)); return clamp(lerp(R, 0.025, Pfuetze), 0.02, 1.0);',
               {'ORM': maske, 'Fleck': fleck, 'Schmutz': schmutz, 'Naesse': nass, 'N': N, 'Pfuetze': pfuetze})
    metall = hlsl(m, -500, 800, AUS.CMOT_FLOAT1, 'return ORM.b;', {'ORM': maske})
    ao = hlsl(m, -500, 900, AUS.CMOT_FLOAT1, 'return lerp(ORM.r, 1.0, Pfuetze);', {'ORM': maske, 'Pfuetze': pfuetze})
    ausgabe(basis, MP.MP_BASE_COLOR)
    ausgabe(normale, MP.MP_NORMAL)
    ausgabe(rau, MP.MP_ROUGHNESS)
    ausgabe(metall, MP.MP_METALLIC)
    ausgabe(ao, MP.MP_AMBIENT_OCCLUSION)
    fertig(m)


# ------------------------------------------------------------------ Haut (Subsurface Scattering) und Stoff
def koerper(name, texturname, kachel, haut):
    c, n, orm = texturen(texturname)
    m = neues_material(name)
    S = unreal.MaterialSamplerType
    uv = knoten(m, unreal.MaterialExpressionTextureCoordinate, -1100, 0, u_tiling=kachel, v_tiling=kachel)
    tc = knoten(m, unreal.MaterialExpressionTextureSample, -800, -200, texture=c, sampler_type=S.SAMPLERTYPE_COLOR)
    tn = knoten(m, unreal.MaterialExpressionTextureSample, -800, 100, texture=n, sampler_type=S.SAMPLERTYPE_NORMAL)
    to = knoten(m, unreal.MaterialExpressionTextureSample, -800, 400, texture=orm, sampler_type=S.SAMPLERTYPE_MASKS)
    for t in (tc, tn, to):
        verbinde(uv, t)
    ton = farbe(m, -800, -400, 'Color', (1, 1, 1, 1))
    mal = knoten(m, unreal.MaterialExpressionMultiply, -400, -200)
    verbinde(tc, mal, 'A', 'RGB')
    verbinde(ton, mal, 'B')
    ausgabe(mal, MP.MP_BASE_COLOR)
    ausgabe(tn, MP.MP_NORMAL, 'RGB')
    ausgabe(to, MP.MP_ROUGHNESS, 'G')
    ausgabe(to, MP.MP_AMBIENT_OCCLUSION, 'R')
    if haut:
        # ohne eigenes Profil nutzt Unreal sein eingebautes Hautprofil
        m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_SUBSURFACE_PROFILE)
        ausgabe(zahl(m, -400, 200, 'Streuung', 0.75), MP.MP_OPACITY)
    fertig(m)


# ------------------------------------------------------------------ Staub, Dreck, Himmel
def staub():
    m = neues_material('M_Staub')
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property('two_sided', True)
    m.set_editor_property('used_with_instanced_static_meshes', True)
    m.set_editor_property('translucency_lighting_mode', unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    uv = knoten(m, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    deck = knoten(m, unreal.MaterialExpressionPerInstanceCustomData, -900, 150, data_index=0)
    form = knoten(m, unreal.MaterialExpressionPerInstanceCustomData, -900, 300, data_index=1)
    rund = hlsl(m, -600, 100, AUS.CMOT_FLOAT1, '''float2 D = UV * 2.0 - 1.0;
float Q = saturate(1.0 - dot(D, D));
float W = 0.65 + 0.35 * sin(D.x * 5.0 + Form * 31.0) * sin(D.y * 4.3 + Form * 17.0);
return saturate(Deck * Q * Q * W);''', {'UV': uv, 'Deck': deck, 'Form': form})
    tiefe = knoten(m, unreal.MaterialExpressionDepthFade, -300, 100, fade_distance_default=14.0)
    verbinde(rund, tiefe)
    ausgabe(farbe(m, -300, -150, 'Color', (0.52, 0.47, 0.40, 1)), MP.MP_BASE_COLOR)
    ausgabe(zahl(m, -300, 300, 'Rauheit', 1.0), MP.MP_ROUGHNESS)
    ausgabe(tiefe, MP.MP_OPACITY)
    fertig(m)
    d = neues_material('M_Dreck')
    d.set_editor_property('used_with_instanced_static_meshes', True)
    ausgabe(farbe(d, -300, 0, 'Color', (0.09, 0.075, 0.055, 1)), MP.MP_BASE_COLOR)
    ausgabe(zahl(d, -300, 200, 'Rauheit', 0.95), MP.MP_ROUGHNESS)
    fertig(d)


def himmel():
    t = importiere('HDRI_Himmel.hdr', 'HDRI_Himmel')
    if not isinstance(t, unreal.TextureCube):
        raise RuntimeError('HDRI wurde nicht als TextureCube importiert')
    m = neues_material('M_Himmel')
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('two_sided', True)
    m.set_editor_property('is_sky', True)
    kamera = knoten(m, unreal.MaterialExpressionCameraVectorWS, -1100, 0)
    blick = hlsl(m, -900, 0, AUS.CMOT_FLOAT3, 'return -V;', {'V': kamera})
    bild = knoten(m, unreal.MaterialExpressionTextureSample, -600, 0, texture=t, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    verbinde(blick, bild)
    sonne = farbe(m, -600, 300, 'Sonne', (-0.407, 0.497, 0.766, 0))
    kraft = zahl(m, -600, 500, 'Helligkeit', 1.0)
    licht = hlsl(m, -300, 100, AUS.CMOT_FLOAT3, '''float S = saturate(dot(normalize(V), normalize(Sonne.xyz)));
return (Bild + float3(1.0, 0.86, 0.62) * (pow(S, 1800.0) * 60.0 + pow(S, 24.0) * 0.7)) * Kraft;''',
                 {'V': blick, 'Bild': bild, 'Sonne': sonne, 'Kraft': kraft})
    ausgabe(licht, MP.MP_EMISSIVE_COLOR)
    fertig(m)


def baue():
    schritte = [('Beton', lambda: flaeche('M_Beton', 'Beton', 200.0, True)),
                ('Lack', lambda: flaeche('M_Lack', 'Lack', 100.0, False)),
                ('Haut', lambda: koerper('M_Haut', 'Haut', 1.0, True)),
                ('Stoff', lambda: koerper('M_Stoff', 'Stoff', 1.5, False)),
                ('Staub', staub), ('Himmel', himmel)]
    fehler = []
    with unreal.ScopedSlowTask(len(schritte), 'Parcours: Materialien werden angelegt') as balken:
        balken.make_dialog(False)
        for name, tun in schritte:
            balken.enter_progress_frame(1, 'Parcours: ' + name)
            try:
                tun()
                unreal.log('Parcours: %s angelegt' % name)
            except Exception:  # ein kaputtes Material darf die anderen nicht aufhalten
                fehler.append(name)
                unreal.log_error('Parcours: %s fehlgeschlagen\n%s' % (name, traceback.format_exc()))
    if fehler:
        text = 'Diese Materialien konnten nicht angelegt werden: %s.\n\nDas Spiel laeuft trotzdem. Bitte das Output Log an Claude schicken (Suche nach "Parcours:").' % ', '.join(fehler)
    else:
        os.makedirs(os.path.dirname(MARKE), exist_ok=True)
        with open(MARKE, 'w') as f:
            f.write(STAND)
        text = 'Alle Materialien sind angelegt. Du kannst jetzt auf Play druecken.\n\nBeim ersten Mal rechnet Unreal noch Shader, dann ruckelt es kurz.'
    unreal.EditorDialog.show_message('Parcours', text, unreal.AppMsgType.OK)


def ist_aktuell():
    try:
        with open(MARKE) as f:
            return f.read().strip() == STAND
    except OSError:
        return False


if not ist_aktuell():
    _griff = None

    def _warten(_):
        # erst loslegen, wenn der Editor alle Assets kennt
        global _griff
        if unreal.AssetRegistryHelpers.get_asset_registry().is_loading_assets():
            return
        unreal.unregister_slate_post_tick_callback(_griff)
        try:
            baue()
        except Exception:
            unreal.log_error('Parcours: ' + traceback.format_exc())

    _griff = unreal.register_slate_post_tick_callback(_warten)
