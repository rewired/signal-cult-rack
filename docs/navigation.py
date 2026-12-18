"""PackOne navigation shared by the module examples and standalone visual studies."""
from collections import Counter

# Panel widths in HP. Keep labels on the top rail, away from knobs and ports.
HP = {
    'FormatMaster':18, 'DistanceField':72, 'Blend':8, 'ColorRamp':24, 'Feedback':12,
    'ColorSource':24, 'Monitor':24, 'Warp':24, 'VectorScope':36, 'Coordinates':36,
    'Transform':12, 'Recorder':16, 'Pixelate':24, 'Scatter':24, 'ChannelSplit':8,
    'ChannelJoin':8, 'SdfBoolean':36, 'Fractal':84, 'FastBlur':24, 'Media':16,
    'DistanceTransform':24, 'Pattern':10, 'Curves':18, 'Grade':12, 'TransferFunction':36,
    'FieldOscillator':36, 'ColorSynth':36, 'InterferenceField':36, 'DistanceField3D':84,
    'Key':12, 'BlendPlus':72, 'Composite':24, 'Filter':24, 'VideoToSignal':14,
    'SignalToVideo':16, 'BrokenFM':48, 'BucketRot':48, 'CrtSim':72, 'GridRot':122,
    'RasterRupture':60, 'TimeField':24, 'Noise':36, 'LFO':9, '8vert':8,
}

ROLES = {
    'FormatMaster':'Canvas', 'DistanceField':'Shape', 'DistanceField3D':'3D shape',
    'SdfBoolean':'Combine', 'ChannelSplit':'Split', 'ChannelJoin':'Join',
    'ColorSource':'Color', 'ColorRamp':'Palette', 'Coordinates':'UV field',
    'Pattern':'Pattern', 'Noise':'Texture', 'Key':'Mask', 'BlendPlus':'Layer mix',
    'Blend':'Mix', 'Feedback':'Trails', 'FieldOscillator':'Oscillator',
    'TransferFunction':'Remap', 'ColorSynth':'Color mix', 'DistanceTransform':'Distance',
    'TimeField':'Time map', 'RasterRupture':'Rupture', 'CrtSim':'CRT', 'FastBlur':'Blur',
    'InterferenceField':'Interference', 'VideoToSignal':'Scan out', 'SignalToVideo':'Raster in',
    'BrokenFM':'FM distortion', 'BucketRot':'Bucket delay', 'GridRot':'Grid delay',
    'VectorScope':'Trace', 'LFO':'Modulation', '8vert':'Level', 'Recorder':'Capture',
}

def add_navigation(patch, featured):
    modules = patch['modules']
    by_id = {m['id']: m for m in modules}
    if any(m['model'] in ('Glue','Goto') for m in modules):
        raise ValueError('Navigation already present')
    key, = [m for m in modules if m['model']=='CableColourKey']
    panels = [m for m in modules if m is not key]
    monitors = [m for m in panels if m['model']=='Monitor']
    feeds = {c['inputModuleId']:(by_id[c['outputModuleId']]['model'], c['outputId'])
             for c in patch['cables'] if c['inputId']==0}

    def priority(m):
        model, port = feeds.get(m['id'], ('',0))
        return (model==featured, model!='Pattern', port==0, m['pos'][0])

    result = max(monitors, key=priority)
    focus = next(m for m in panels if m['model']==featured)
    if focus is result:
        focus = next(m for m in panels if m['model']=='Pattern')
    counts = Counter(m['model'] for m in panels)
    seen = Counter()
    labels = []
    for m in panels:
        model = m['model']
        seen[model] += 1
        text = ROLES.get(model,model)
        if model=='Monitor':
            source, port = feeds.get(m['id'], ('',0))
            text = 'Result' if m is result else 'Preview'
            if source=='Pattern': text = 'Original'
            if source=='DistanceField' and len(monitors)>1: text = 'Mask'
            if source=='BlendPlus' and port: text = 'Layer '+str(port)
            if source=='ChannelSplit': text = 'Channel '+str(port+1)
            if len(monitors)==1: text = 'Result'
        elif counts[model]>1:
            text += ' '+chr(64+seen[model])
        color = '#ffe593' if model in ('LFO','8vert') else '#7afcff'
        # GLUE places the left edge, not the midpoint, at x.
        width = 10.0*len(text)+12.0
        left = (HP[model]*15.0-width)/2.0
        if left < 0:
            raise ValueError(f'Label exceeds {model} panel width')
        labels.append(dict(moduleId=m['id'], text=text, x=left, y=1.0,
                           width=width, size=15.0, angle=0.0, skew=0.0,
                           color=color, fontColor='#121216', opacity=1.0, font=0))

    # Leave existing modules and wires in place. Insert the pair after the palette.
    x,y = key['pos']
    key['pos'] = [x-6,y]
    def add(mid, slug, pos, data):
        if mid in by_id:
            raise ValueError('Duplicate navigation module ID')
        modules.append(dict(id=mid, plugin='Stoermelder-P1', model=slug, version='2.7.0',
                            pos=[pos,y], params=[], data=data))
    targets = {1:result['id'], 6:focus['id']}
    points = [dict(moduleId=targets.get(i,-1),zoom=-0.35) for i in range(1,11)]
    add(621,'Goto',x-2,dict(centerModule=1, ignoreZoom=False, smoothTransition=True,
                             triggerMode=0, jumpPoints=points))
    add(620,'Glue',x+1,dict(labels=labels, skewLabels=False, cableLabels=[]))


def check_navigation(patch):
    modules = patch['modules']
    ids = {m['id'] for m in modules}
    glue, = [m['data'] for m in modules if m['model']=='Glue']
    goto, = [m['data'] for m in modules if m['model']=='Goto']
    if not glue['labels'] or goto['jumpPoints'][0]['moduleId'] not in ids:
        raise ValueError('Missing labels or primary jump')
    for label in glue['labels']:
        if label['moduleId'] not in ids or not label['text'].strip():
            raise ValueError('Invalid GLUE target')
        if any(type(label[k]) is not float for k in ('x','y','width','size','angle','skew','opacity')):
            raise ValueError('GLUE geometry requires JSON real numbers')
        if min(label['width'], label['size'], label['opacity'])<=0:
            raise ValueError('Invisible GLUE label')
    for point in goto['jumpPoints']:
        if point['moduleId']!=-1 and point['moduleId'] not in ids:
            raise ValueError('Missing GOTO destination')
