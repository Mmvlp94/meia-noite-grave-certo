# Meia Noite Grave Certo (VST3)

Analisador de grave da Meia Noite Produções, feito para funk e trap. Coloque no canal do kick, do 808 ou no master.

- **Nota do grave:** detecta em tempo real a nota fundamental do kick ou do 808 (de 27 a 260 Hz), com a afinação em cents. Ignora a varredura do ataque do kick e mede o corpo, que é o que soa como nota.
- **Bate com o tom?** Escolha o tom e a escala da música: o plugin mostra se a nota está no tom, qual grau ela é (tônica, quinta...) e quantos semitons subir ou descer para cair no tom ou na tônica.
- **Fase e estéreo no grave:** abaixo do corte (120 Hz por padrão, ajustável de 60 a 200 Hz) mostra a correlação de fase entre L e R, quanto do grave está no estéreo e quanto ele perde somado em mono (paredão, celular, caixinha).

O plugin só mede: o áudio passa intacto, bit a bit.

Parte da coleção de plugins Meia Noite, com o kit visual MNKit (pasta `MNKit`).

## Baixar

https://github.com/Mmvlp94/meia-noite-grave-certo/releases/latest/download/MeiaNoiteGraveCerto-VST3-Windows.zip

## Instalar (Windows)

1. Extraia o zip. Dentro dele está a pasta `Meia Noite Grave Certo.vst3`.
2. Copie essa pasta inteira para `C:\Program Files\Common Files\VST3`.
3. Na DAW, reescaneie os plugins. Ele aparece como analisador, em "Meia Noite Producoes".

## Dicas

- Para ler a nota, isole o kick ou o 808 (coloque o plugin no canal dele). No master, a nota pode misturar com o baixo e outros graves.
- "Fora de fase" significa que L e R se cancelam: no mono o grave some.
- Duplo clique no knob de corte volta para 120 Hz.

## Observações

- Este projeto usa o JUCE com licença AGPLv3, por isso o repositório precisa ser público. Para vender o plugin ou fechar o código, é preciso uma licença paga do JUCE.
- O plugin já inclui o runtime do Visual C++, então não precisa instalar nada extra no PC.
