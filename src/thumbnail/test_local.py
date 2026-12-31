"""Run from source root under Xvfb, passing the viewer path. Uses Pillow."""
from pathlib import Path
from PIL import Image
import tempfile, subprocess, sys, os
exe=Path(sys.argv[1]).resolve()
model=Path('samples/tiles.fbx').read_bytes()
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    work=root/'小屋 模型'
    work.mkdir()
    def run(out,mode='--local-material',expect=0,src='house.fbx'):
        args=[exe,src,'--thumbnail',out]+([mode] if mode else [])
        result=subprocess.run(args,cwd=work,capture_output=True,timeout=10)
        assert result.returncode==expect,(args,result.returncode,result.stderr)
        if expect:return
        im=Image.open(work/out)
        assert im.size==(512,512)
        return im.convert('RGB').tobytes()
    def use(path):
        (work/'house.fbx').write_bytes(model.replace(b'tiles.png',path.encode()))
    use('tiles.png')
    white=run('white.png','')
    assert run('missing.png')==white
    def red(p):
        Image.new('RGB',(8,8),(255,0,0)).save(p)
    red(work/'tiles.png')
    orig=(work/'tiles.png').read_bytes()
    pixels=run('red.png')
    assert pixels==run('normal.png','--material') and pixels!=white
    count=sum(r>90 and g<10 and b<10 for r,g,b in zip(*[pixels[k::3] for k in range(3)]))
    print('red pixels',count)
    assert count>10000
    run('tiles.png',expect=1)
    assert (work/'tiles.png').read_bytes()==orig and (work/'house.fbx').read_bytes()==model
    red(work/'色 卡.jpg')
    use('色 卡.jpg')
    assert run('jpeg.png')==run('normal-jpeg.png','--material')!=white
    red(root/'outside.png')
    (work/'link.png').symlink_to(root/'outside.png')
    os.link(root/'outside.png',work/'hard.png')
    (work/'fork.png').symlink_to(root/'new.png')
    run('fork.png',expect=1)
    assert not (root/'new.png').exists()
    run('../bad.png',expect=2)
    run('bad.png',src='../house.fbx',expect=2)
    (work/'child').mkdir()
    red(work/'child'/'tiles.png')
    (work/'damaged.png').write_bytes(orig[:16])
    with (work/'large.png').open('wb') as f:
        f.write(orig);f.truncate((16<<20)+1)
    for i,p in enumerate(['../outside.png',str(root/'outside.png'),'//server/share/a.png','C:/fake.png',
                          'link.png','hard.png','child/tiles.png','large.png','damaged.png','../小屋 模型/tiles.png']):
        use(p)
        assert run(f'blocked{i}.png')==white,p
    (work/'house.fbx').write_bytes(Path('samples/packed.fbx').read_bytes())
    assert run('embedded.png')==run('normal-embedded.png','--material')!=white
    print('OK local material, fallback, links, bounds, no overwrite')
    # The hand-test house has two separate base maps and an unbound embedded image.
    folder=Path('samples/材质测试')
    src=(folder/'小屋.fbx').read_bytes()
    (work/'house.fbx').write_bytes(src)
    for name in ['wall.jpg','roof.bmp']:
        (work/name).write_bytes((folder/name).read_bytes())
    both=run('both.png')
    blank=run('blank.png','')
    assert both!=blank and both==run('standard.png','--material')
    for name in ['wall.jpg','roof.bmp']:
        f=work/name
        good=f.read_bytes()
        red(f)
        diff=run(name+'.png')
        changed=sum(diff[i:i+3]!=both[i:i+3] for i in range(0,len(diff),3))
        print(name,'changed pixels',changed)
        assert changed>1000
        f.unlink()
        assert run(name+'-missing.png')==blank
        f.write_bytes(good)
    bmp=work/'roof.bmp'
    good=bmp.read_bytes()
    for i,data in enumerate([good[:-1],good[:18]+bytes([255])*4+good[22:],good[:30]+bytes([1])+good[31:]]):
        bmp.write_bytes(data)
        assert run(f'bad-bmp{i}.png')==blank
    assert (work/'house.fbx').read_bytes()==src
