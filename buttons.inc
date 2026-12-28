                    const auto stick=padGetStickPos(&pad,0);
                    const bool up=stick.y>16000, below=stick.y<-16000;
                    FrontendInput input;
                    input.up=(down&HidNpadButton_Up) || (up&&!stick_up);
                    input.down=(down&HidNpadButton_Down) || (below&&!stick_down);
                    input.accept=down&HidNpadButton_A;
                    input.profiles=down&HidNpadButton_X;
                    input.back=down&(HidNpadButton_B|HidNpadButton_Plus);
                    stick_up=up; stick_down=below;
