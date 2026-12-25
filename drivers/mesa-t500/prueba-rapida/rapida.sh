set -e; [ -n "$NO" ] || bash /tmp/aqui.sh > /tmp/aq.txt || { cat /tmp/aq.txt; exit 1; }
cd /home/claude/rapido/rama; rm -f prueba.zip; zip -qj prueba.zip ../sal/T500Dxva.exe ../sal/T500CuboD3D.exe ../sal/T500CuboD3D.pdb ../sal/libgallium_d3d10.dll ../sal/libgallium_d3d10.pdb
git add -A; git commit -q --amend -m "Prueba rapida" 2>/dev/null || git commit -qm "Prueba rapida"; git push -qf origin prueba-rapida; H=$(git rev-parse HEAD); sleep 12
R=$(gh run list -R QuickGame2009/SM-T500-Windows-arm -b prueba-rapida -L3 --json databaseId,headSha -q ".[]|select(.headSha==\"$H\")|.databaseId"); for i in $(seq 90); do S=$(gh run view $R -R QuickGame2009/SM-T500-Windows-arm --json status -q .status); [ "$S" = completed ] && break; sleep 5; done; echo "$S"
gh run view $R -R QuickGame2009/SM-T500-Windows-arm --log | sed "/Post job cleanup/,\$d" | cut -f3- | sed 's/^[^ ]*Z //' > /tmp/rapida.txt; sed -n '/^---- /,$p' /tmp/rapida.txt | grep -v "^\s*$" | cut -c1-230 | awk '!v[$0]++' | head -${N:-150}
gh run download $R -R QuickGame2009/SM-T500-Windows-arm -n venus -D /tmp/ven 2>/dev/null; ls -la /tmp/ven 2>/dev/null
