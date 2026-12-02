clc; close all; clear;

%{
transformacion recurrente: r_a,c = r_a,b + R_a,b * r_b,c

matrices de rotacion:
    R_x(th) =   [  1,        0,         0;
                   0,  cos(th),  -sin(th);
                   0,  sin(th),   cos(th)];
    R_y(th) =   [  cos(th),   0,   sin(th);
                         0,   1,         0;
                  -sin(th),   0,   cos(th)];
    R_z(th) =   [  cos(th), -sin(th),   0;
                   sin(th),  cos(th),   0;
                         0,        0,   1];
%}

%% Datos

% distancias al centro
r12 = 10;
r13 = 10;
r15 = 10;

% phi (rho): radio de las ruedas.
phi = 5;

%% Parametros de simulacion

dt = 0.01;           % paso integracion (s)
Tf = 20;             % tiempo simulacion (s)
N  = Tf/dt;          % pasos

% pose inicial del robot
x5 = 0;
y5 = 0;
q1 = 0;              % orientacion inicial

% vectores trayectoria (grafica)
X5 = zeros(1,N);
Y5 = zeros(1,N);
Q1 = zeros(1,N);
T  = zeros(1,N);

%% simulacion
for k = 1:N
    t = k*dt;

    if t < 5
    % linea recta - misma velocidad ruedas
                dq2 = 2;
                dq3 = 2;

    elseif q1 < 2*pi
    % giro - velocidades distintas -> dq1 != 0
                dq2 = 3;
                dq3 = 1;
    else
    % linea recta
                dq2 = 2;
                dq3 = 2;
    end

    % vel angular q1
    dq1 = (phi / (r12 + r13)) * (dq2 - dq3);

    % matriz de o5
    x11 =  ((phi/2) * cos(q1)) - ((r15*phi)/(r12+r13)) * sin(q1);
    x12 =  ((phi/2) * cos(q1)) + ((r15*phi)/(r12+r13)) * sin(q1);
    x21 =  ((phi/2) * sin(q1)) + ((r15*phi)/(r12+r13)) * cos(q1);
    x22 =  ((phi/2) * sin(q1)) - ((r15*phi)/(r12+r13)) * cos(q1);

    matrix = [ x11, x12;
               x21, x22];

    % calculo vels
    dxy = matrix * [dq2; dq3];
    dx5 = dxy(1);
    dy5 = dxy(2);

    % integracion por Euler paa variables (aprox)
    x5 = x5 + dx5 * dt;
    y5 = y5 + dy5 * dt;
    q1 = q1 + dq1 * dt;

    X5(k) = x5;
    Y5(k) = y5;
    Q1(k) = q1;
    T(k)  = t;
end

%% Graficas

figure;
plot(T, Q1, 'r-', 'LineWidth', 1.5);
grid on;
xlabel('t (s)'); ylabel('q_1 (rad)');
title('Orientacion q_1 en el tiempo');

%% Visualizacion del robot

R = r15;              % (asumiendo r12 = r13 = r15)
theta = linspace(0, 2*pi, 60);

figure;
hold on; grid on; axis equal;
xlabel('x'); ylabel('y');
title('Simulacion del robot circular');
xlim([min(X5)-2*R, max(X5)+2*R]);
ylim([min(Y5)-2*R, max(Y5)+2*R]);

paso_a = 20;   % pasos de dibujo frame (para no hacerlo muy lento)


q1k = Q1(1);
o5 = [X5(1); Y5(1)];
o1 = o5 - r15 * [cos(q1k); sin(q1k)];
o3 = o1 + r13 * [-sin(q1k); cos(q1k)];
o2 = o1 - r12 * [-sin(q1k); cos(q1k)];

circ_x = o1(1) + R*cos(theta);
circ_y = o1(2) + R*sin(theta);

h_traj   = plot(X5, Y5, 'b', 'LineWidth', 1);      % trayectoria de fondo
h_circ   = plot(circ_x, circ_y, 'y-', 'LineWidth', 1.5);              % cuerpo circular
h_orient = plot([o1(1) o5(1)], [o1(2) o5(2)], 'k--');                 % linea de orientacion

h_o1 = plot(o1(1), o1(2), 'ko', 'MarkerFaceColor', 'k', 'MarkerSize', 8);   % O1: centro
h_o2 = plot(o2(1), o2(2), 'go', 'MarkerFaceColor', 'g', 'MarkerSize', 8);   % O2: rueda
h_o3 = plot(o3(1), o3(2), 'mo', 'MarkerFaceColor', 'm', 'MarkerSize', 8);   % O3: rueda
h_o5 = plot(o5(1), o5(2), 'ro', 'MarkerFaceColor', 'r', 'MarkerSize', 8);   % O5: frente

legend('trayectoria','cuerpo','','O_1 (centro)','O_2 (rueda)','O_3 (rueda)', ...
'O_5 (frente)', 'Location','bestoutside');

for k = 1:paso_a:N

    q1k = Q1(k);
    o5 = [X5(k); Y5(k)];

    % forrmulas
    o1 = o5 - r15 * [cos(q1k); sin(q1k)];
    o3 = o1 + r13 * [-sin(q1k); cos(q1k)];
    o2 = o1 - r12 * [-sin(q1k); cos(q1k)];

    % cuerpo del robot (circulo)
    circ_x = o1(1) + R*cos(theta);
    circ_y = o1(2) + R*sin(theta);

    set(h_circ,   'XData', circ_x, 'YData', circ_y);
    set(h_orient, 'XData', [o1(1) o5(1)], 'YData', [o1(2) o5(2)]);

    set(h_o1, 'XData', o1(1), 'YData', o1(2));
    set(h_o2, 'XData', o2(1), 'YData', o2(2));
    set(h_o3, 'XData', o3(1), 'YData', o3(2));
    set(h_o5, 'XData', o5(1), 'YData', o5(2));

    disp(o5)
    disp(o1)

    drawnow;
end